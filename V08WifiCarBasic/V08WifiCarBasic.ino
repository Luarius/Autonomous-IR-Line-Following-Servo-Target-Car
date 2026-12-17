#include <Arduino.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <cstdio>
#include "ControlPage.h"
#if __has_include("HotspotConfig.h")
#include "HotspotConfig.h"
#else
#include "HotspotConfig.example.h"
#endif
#include "MarkerTrack.h"

// V0.8：从车头朝前看，由左到右 OUT1～OUT8。
constexpr uint8_t LINE[] = {48, 7, 8, 9, 10, 11, 38, 40};
constexpr uint8_t RIGHT_IN1 = 12, RIGHT_IN2 = 13;
constexpr uint8_t LEFT_IN1  = 14, LEFT_IN2  = 15;
constexpr uint8_t STEER_PIN = 47;
constexpr uint8_t PAN_PIN = 1, IR_TX = 41, IR_RX = 42;
constexpr bool PAN_REVERSED = false;  // 如实际安装方向反了，改 true，仅影响云台
constexpr uint8_t IR_MODULE_ADDRESS = 0xFA;
constexpr uint8_t IR_CROSS_DEFAULT = 0x01, IR_CAP_DEFAULT = 0x02;
constexpr uint32_t ADVANCE_MAX_MS = 5000;

constexpr bool BLACK_LEVEL = HIGH;        // 旧工程实测：黑线输出高
constexpr int STEER_SIGN = 1;             // +1：脉宽增加，车轮右转
constexpr int STEER_CENTER = 1500;        // 单位 µs
constexpr int STEER_LIMIT = 250;          // 原循迹舵量的逻辑上限，保留原判定
constexpr int STEER_LEFT_US = 1250;
constexpr int STEER_RIGHT_US = 2000;      // 低于 2320 的实测机械行程，减小右弯过冲
constexpr int STEER_LEFT_OFFSET = STEER_CENTER - STEER_LEFT_US;
constexpr int STEER_RIGHT_OFFSET = STEER_RIGHT_US - STEER_CENTER;
constexpr int KP = 60;                   // 左右共用原左弯的循迹增益
constexpr int GAP_LEGACY_RIGHT_KP = 82;  // 仅用于保持旧版空白补舵的舍入结果
constexpr int MANUAL_TURN = 180;          // 手动左/右的舵量
constexpr int AUTO_PWM = 70;              // 直线 PWM，不是实测车速
constexpr int CORNER_PWM_DROP = 12;       // 大弯相对直线的降幅
constexpr int CORNER_STEER = 125;         // 舵量超过此值按弯道跑
constexpr uint32_t LINE_GRACE_MS = 250;   // 短缺口保持上一拍方向，超时保护停车
constexpr uint32_t FIRST_LINE_WAIT_MS = 500; // 模式 1 起步无信号先静止等待
constexpr uint32_t AUTO_COMMAND_TIMEOUT = 1400; // 循迹容忍短延迟；真实掉 Wi-Fi 立即停
constexpr int DRIVE_PWM_MIN = 61;         // 非零驱动必须高于 60%，停车仍是 0
constexpr int MANUAL_PWM = DRIVE_PWM_MIN;
constexpr uint32_t COMMAND_TIMEOUT = 400;
constexpr uint32_t REVERSE_PAUSE = 100;

enum Motion { Stop = 0, Forward, Left, Right, Back, Auto, SteerTest, MarkerAuto };
bool isAuto(Motion m) { return m == Auto || m == MarkerAuto; }
portMUX_TYPE commandLock = portMUX_INITIALIZER_UNLOCKED;
uint32_t sessionId = 0, lastSeq = 0, lastCommand = 0, startSeq = 0, startAt = 0;
Motion motion = Stop;
uint8_t edgeCommand = 0;                  // 6、7 同时压线时的油门指令，仅用于状态显示
int testOffset = 0;                       // 仅停车调舵模式使用
int requestedSpeed = AUTO_PWM;           // 两个自动模式的直线目标油门
int manualPan = 90;                      // 0 左、90 中、180 右；独立于前轮
uint8_t manualFire = 0;
uint8_t crossCode = IR_CROSS_DEFAULT, capCode = IR_CAP_DEFAULT;
int32_t crossAdvance = 0, capAdvance = 0;
int gapPercent = 100, bendPercent = 75;
int normalP = 25, normalD = 8; // only updated by ordinary tracking commands
int infraredP = 25, infraredD = 8, infraredCorner = DRIVE_PWM_MIN;
struct SteerReadout {
  int pulse = STEER_CENTER, gapMask = -1, gapOffset = 0;
  bool gapRecorded = false;
};
SteerReadout steerReadout;
bool frontIrEnabled = false;              // 停车后可在网页修改，下次启动锁定
bool panReady = false;
const char *markerStatus = "模式 2 · 正在循迹";
const char *normalStatus = "正在循迹";
MarkerTrack markers;

int appliedPan = -1;
void setPan(int degrees) {
  if (!panReady || appliedPan == degrees) return;
  appliedPan = degrees;
  const int angle = PAN_REVERSED ? 180 - degrees : degrees;
  const int pulse = 1000 + angle * 1000 / 180;
  ledcWrite(PAN_PIN, (uint32_t(pulse) * 16384 + 10000) / 20000);
}

constexpr bool validIrCode(int code) { return code >= 1 && code <= 3; }

bool sendIr(uint8_t selection) {
  // 红外码只改变五字节帧的第 4 字节。
  if (!validIrCode(selection)) return false;
  const uint8_t frame[] = {IR_MODULE_ADDRESS, 0xF1, 0x01, selection, 0x01};
  return Serial1.write(frame, sizeof frame) == sizeof frame;
}
const char *stopReason = "已停车";         // 与 motion 一起由 commandLock 保护

void expireCommand(uint32_t now) {         // 调用方持有 commandLock
  const uint32_t limit = isAuto(motion) ? AUTO_COMMAND_TIMEOUT : COMMAND_TIMEOUT;
  if (motion != Stop && now - lastCommand >= limit) {
    motion = Stop;
    stopReason = "网页指令超时，已保护停车";
  }
}

uint32_t lastDrivenAt = 0;
int lastDirection = 0;
bool outputsReady = false;
uint32_t shownIp = 0, lastIpCheck = 0;

int steeringPulse(int offset) {
  return constrain(STEER_CENTER + STEER_SIGN * offset, STEER_LEFT_US, STEER_RIGHT_US);
}

void steer(int offset) {
  const int pulse = steeringPulse(offset);
  ledcWrite(STEER_PIN, (uint32_t(pulse) * 16384 + 10000) / 20000); // 50 Hz, 14 bit
}

void motor(int power, uint32_t now) {
  const int direction = (power > 0) - (power < 0);
  // 正反向之间留一点断电时间。停车不等这个间隔。
  if (direction != 0 && lastDirection != 0 && direction != lastDirection &&
      now - lastDrivenAt < REVERSE_PAUSE) power = 0;

  const uint32_t duty = power ? max(abs(power), DRIVE_PWM_MIN) * 255 / 100 : 0;
  if (power > 0) {
    ledcWrite(RIGHT_IN1, 0);
    ledcWrite(LEFT_IN2, 0);
    ledcWrite(RIGHT_IN2, duty); // A 右轮：IN2 前进
    ledcWrite(LEFT_IN1, duty); // B 左轮：IN1 前进
  } else if (power < 0) {
    ledcWrite(RIGHT_IN2, 0);
    ledcWrite(LEFT_IN1, 0);
    ledcWrite(RIGHT_IN1, duty);
    ledcWrite(LEFT_IN2, duty);
  } else {
    ledcWrite(RIGHT_IN1, 0);
    ledcWrite(RIGHT_IN2, 0);
    ledcWrite(LEFT_IN1, 0);
    ledcWrite(LEFT_IN2, 0);
  }
  if (power != 0) {
    lastDirection = direction;
    lastDrivenAt = now;
  }
}

// 标准做法：黑线在哪几路，就取那些路的位置平均，按偏差打舵。
uint8_t readLine(int &offset, int &gapRaw) {
  constexpr int weight[] = {-7, -5, -3, -1, 1, 3, 5, 7};
  int sum = 0, count = 0;
  uint8_t mask = 0;
  for (int i = 0; i < 8; ++i) {
    if (digitalRead(LINE[i]) == BLACK_LEVEL) {
      mask |= uint8_t(1u << i);
      sum += weight[i];
      ++count;
    }
  }
  offset = count ? KP * sum / count : 0;
  gapRaw = (count && sum > 0) ? GAP_LEGACY_RIGHT_KP * sum / count : offset;
  return mask;
}

// 左右共用逻辑行程；只在最后把正向数值换算成右侧实际脉宽。
// 直线微调不放大；75% 时保留已能过弯的 1875 µs，硬上限仍为 2000 µs。
constexpr int SERVO_FINE_ZONE = 30;
int trackToPhysical(int logical) {
  if (logical <= SERVO_FINE_ZONE) return logical;
  if (logical <= 187) return SERVO_FINE_ZONE + ((logical - SERVO_FINE_ZONE) * 345 + 78) / 157;
  return min(STEER_RIGHT_OFFSET, 375 + ((logical - 187) * 125 + 31) / 63);
}

int physicalToTrack(int physical) {
  if (physical <= SERVO_FINE_ZONE) return physical;
  if (physical <= 375) return SERVO_FINE_ZONE + ((physical - SERVO_FINE_ZONE) * 157 + 172) / 345;
  return 187 + ((physical - 375) * 63 + 62) / 125;
}

struct GapSteering {
  static constexpr uint32_t SettleMs = 180;
  int bias = 0, latestMask = -1;
  bool inGap = false;
  uint32_t gapAt = 0;

  void line(int raw, uint8_t mask) {
    latestMask = mask;
    // 将左右各自的循迹增益去掉，只按最后一帧探头位置做同等补舵。
    const int gain = raw >= 0 ? GAP_LEGACY_RIGHT_KP : KP;
    const int pos = (abs(raw) * 100 + gain / 2) / gain;
    const int amount = (12 * pos + 2 * pos * pos / 100 + 50) / 100;
    bias = raw < 0 ? -amount : amount;
    inGap = false;
  }

  int blank(uint32_t now, int percent) {
    if (!inGap) { inGap = true; gapAt = now; }
    const uint32_t elapsed = now - gapAt;
    // 进入空白立即换成以中位为基准的短补舵，随后收至中位，不维持弯道舵量。
    const int scaled = constrain(bias * percent / 100, -220, 220);
    return elapsed >= SettleMs ? 0 : scaled * int(SettleMs - elapsed) / int(SettleMs);
  }
};

// 右舵目标随探头偏差平滑增长，不在弯道判定门槛从小舵跳到大舵。
int rightSteeringTarget(int raw, int turnPercent) {
  constexpr int Begin = 90, Span = STEER_LIMIT - Begin;
  if (raw <= Begin) return constrain(raw / 3, 0, SERVO_FINE_ZONE);
  const int x = min(raw - Begin, Span);
  const int range = STEER_LIMIT * turnPercent / 100 - SERVO_FINE_ZONE;
  constexpr int Den = Span * Span * Span;
  return SERVO_FINE_ZONE + (range * x * x * (3 * Span - 2 * x) + Den / 2) / Den;
}

struct TrackSteering {
  static constexpr uint32_t EnterMs = 15, ReleaseMs = 30;
  static constexpr uint32_t RightHoldMs = 70, RightFadeMs = 50, RightWhiteMs = 25;
  static constexpr uint32_t SingleHoldMs = 160, SingleFadeMs = 70, PairConfirmMs = 40;
  uint32_t candidateSince = 0, lastAt = 0, lastBendAt = 0, lastRightAt = 0, pairSince = 0;
  bool haveTime = false, rightArc = false, centerPair = false;
  int candidateSign = 0, activeBend = 0, bendRequest = 0, applied = 0, rightFloor = 0;

  bool keepOnWhite(uint32_t now) const {
    return rightArc && haveTime && applied > SERVO_FINE_ZONE && now - lastAt < RightWhiteMs;
  }

  void interrupted() {
    candidateSign = activeBend = 0;
    haveTime = rightArc = centerPair = false;
  }

  int update(uint8_t mask, int raw, uint32_t now, int &bendSign, int turnPercent) {
    bendSign = 0;
    if (mask == 0xFF) { *this = TrackSteering{}; return 0; }
    const int direction = abs(raw) >= CORNER_STEER ? (raw > 0 ? 1 : -1) : 0;
    if (direction != candidateSign) { candidateSign = direction; candidateSince = now; }
    if (direction && (direction == activeBend || now - candidateSince >= EnterMs)) {
      activeBend = direction;
      lastBendAt = now;
      bendRequest = constrain(raw, -STEER_LIMIT, STEER_LIMIT);
    } else if (activeBend && now - lastBendAt >= ReleaseMs) {
      activeBend = 0;
    }
    bendSign = activeBend;
    int target = bendSign ? bendRequest * turnPercent / 100
                          : direction ? direction * 45 : constrain(raw / 3, -30, 30);
    if (bendSign > 0 || (!bendSign && raw > 0)) {
      target = rightSteeringTarget(raw, turnPercent);
      if (!bendSign && direction > 0)
        target = min(target, rightSteeringTarget(CORNER_STEER, turnPercent));
      if (bendSign > 0 && direction != 1) {
        // 短暂压回中线时逐步松舵，避免先松开、下一帧又猛补。
        const int remaining = int(ReleaseMs - min(ReleaseMs, now - lastBendAt));
        const int held = rightSteeringTarget(bendRequest, turnPercent);
        target += max(0, held - target) * remaining / int(ReleaseMs);
      }
    }
    // 单亮 4 或 5 只能说明黑线扫过一个中心探头，不能直接判出弯。
    constexpr uint8_t Center4 = 0x08, Center5 = 0x10, BothCenter = Center4 | Center5;
    if (mask != BothCenter) centerPair = false;
    else if (!centerPair) { centerPair = true; pairSince = now; }
    const bool ambiguous = mask == Center4 || mask == Center5 ||
                           (centerPair && now - pairSince < PairConfirmMs);
    const uint32_t age = now - lastRightAt;
    const bool leftLine = raw <= -90 && (mask & 0x07) && !(mask & 0xF0);

    // 与油门判定解耦。明显的左侧线立即取消右舵保持，浅左弯也不必等大弯确认。
    if (bendSign > 0 && direction > 0) {
      rightArc = true;
      lastRightAt = now;
      rightFloor = max(SERVO_FINE_ZONE, target * 60 / 100);
    } else if (bendSign < 0 || leftLine ||
               (rightArc && age >= (ambiguous ? SingleHoldMs + SingleFadeMs : RightHoldMs + RightFadeMs))) {
      if (leftLine && bendSign > 0)
        target = direction < 0 ? -45 : constrain(raw / 3, -30, 30);
      rightArc = false;
    }
    const int limit = STEER_LIMIT * turnPercent / 100;
    if (rightArc && ambiguous) {
      const uint32_t fade = age > SingleHoldMs ? min(SingleFadeMs, age - SingleHoldMs) : 0;
      // 只维持当前舵角，单灯不能再加舵；一直单亮时仍会在有限时间内松开。
      const int held = min(applied, limit);
      const int cap = limit * int(SingleFadeMs - fade) / int(SingleFadeMs);
      target = max(target, min(held, cap));
    } else if (rightArc && !(bendSign > 0 && direction > 0)) {
      const uint32_t fade = age > RightHoldMs ? min(RightFadeMs, age - RightHoldMs) : 0;
      const int floor = rightFloor * int(RightFadeMs - fade) / int(RightFadeMs);
      target = max(target, min(applied, min(floor, limit)));
    }
    if (!bendSign && abs(target) <= 8) target = 0;

    // 过弯时保持短暂的探头换位，舵量逐步靠近目标，出弯更慢地回正。
    // 确认空白、停车和标志动作仍由各自路径接管。
    const int elapsed = int(min(uint32_t(10), haveTime ? now - lastAt : uint32_t(5)));
    lastAt = now;
    haveTime = true;
    const int error = target - applied;
    if (!elapsed || !error) return trackToPhysical(applied);
    const bool adding = bendSign && ((applied >= 0 && error > 0 && bendSign > 0) ||
                                    (applied <= 0 && error < 0 && bendSign < 0));
    const int rate = adding ? (bendSign > 0 ? 5 : 8) : 4;
    const int amount = abs(error);
    const int eased = (amount * elapsed + 12 - 1) / 12;
    const int change = min(amount, min(elapsed * rate, eased));
    applied += error > 0 ? change : -change;
    return trackToPhysical(applied);
  }
};

int trackingPower(int bendSign, int speed, int corner) {
  return bendSign ? corner : speed;
}

#include "NormalTrack.h"  // 普通循迹
#include "InfraredTrack.h"  // 红外循迹，参数与状态独立

esp_err_t reply(httpd_req_t *req, const char *status, const char *body) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_sendstr(req, body);
}

esp_err_t page(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_sendstr(req, CONTROL_PAGE);
}

bool panelRequest(httpd_req_t *req) {
  char h[4];
  return httpd_req_get_hdr_value_str(req, "X-Car-Panel", h, sizeof h) == ESP_OK &&
         h[0] == '1' && h[1] == '\0';
}

// 掉热点时让旧网页会话失效，重连后必须刷新，不能自动恢复动作。
void onWiFiEvent(arduino_event_id_t event) {
  if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED && event != ARDUINO_EVENT_WIFI_STA_LOST_IP) return;
  portENTER_CRITICAL(&commandLock);
  motion = Stop;
  manualFire = 0;
  manualPan = 90;
  stopReason = "小车热点断开，已停车；重连后请刷新网页";
  if (++sessionId == 0) ++sessionId;
  lastSeq = 0;
  portEXIT_CRITICAL(&commandLock);
}

esp_err_t claim(httpd_req_t *req) {
  if (!panelRequest(req)) return reply(req, "403 Forbidden", "请使用小车网页");
  portENTER_CRITICAL(&commandLock);
  motion = Stop;
  manualFire = 0;
  manualPan = 90;
  stopReason = "控制页已重新连接，车辆已停车";
  if (++sessionId == 0) ++sessionId;
  const uint32_t id = sessionId;
  lastSeq = 0;
  portEXIT_CRITICAL(&commandLock);
  char value[16];
  snprintf(value, sizeof value, "%lu", (unsigned long)id);
  return reply(req, "200 OK", value);
}

esp_err_t command(httpd_req_t *req) {
  if (!panelRequest(req)) return reply(req, "403 Forbidden", "请使用小车网页");
  char query[192];
  int cornerPwm = InfraredTrackSteering::DefaultCornerPwm;
  int end = -1, pdEnd = -1, pGain = NormalTrackSteering::DefaultP, dGain = NormalTrackSteering::DefaultD;
  unsigned long id, seq;
  int action, requested, offset, speed, xCode, cCode, xMs, cMs, front, gapAdjustment, bendAdjustment;
  if (httpd_req_get_url_query_str(req, query, sizeof query) != ESP_OK ||
      sscanf(query, "id=%lu&seq=%lu&a=%d&m=%d&u=%d&v=%d&x=%d&c=%d&xf=%d&cf=%d&f=%d&g=%d&b=%d%n",
             &id, &seq, &action, &requested, &offset, &speed, &xCode, &cCode, &xMs, &cMs, &front, &gapAdjustment, &bendAdjustment, &end) != 13 || end < 0 ||
      (query[end] && ((requested != Auto && requested != MarkerAuto) || (action != 1 && action != 2) ||
        (requested == Auto ?
          sscanf(query + end, "&p=%d&d=%d%n", &pGain, &dGain, &pdEnd) != 2 :
          sscanf(query + end, "&p=%d&d=%d&k=%d%n", &pGain, &dGain, &cornerPwm, &pdEnd) != 3) ||
        pdEnd < 0 || query[end + pdEnd])) ||
      pGain < 0 || pGain > (requested == MarkerAuto ? InfraredTrackSteering::MaxP : NormalTrackSteering::MaxP) ||
      dGain < 0 || dGain > (requested == MarkerAuto ? InfraredTrackSteering::MaxD : NormalTrackSteering::MaxD) ||
      cornerPwm < DRIVE_PWM_MIN || cornerPwm > 95 ||
      !validIrCode(xCode) || !validIrCode(cCode) || (front != 0 && front != 1) ||
      xMs < -int(ADVANCE_MAX_MS) || xMs > int(ADVANCE_MAX_MS) ||
      cMs < -int(ADVANCE_MAX_MS) || cMs > int(ADVANCE_MAX_MS) ||
      gapAdjustment < 0 || gapAdjustment > 200 || bendAdjustment < 40 || bendAdjustment > 100 ||
      (action == 4 && !validIrCode(offset)) ||
      action < 0 || action > 4 || requested < 0 || requested > MarkerAuto ||
      speed < 45 || speed > 95 ||
      (action <= 2 && (offset < -STEER_LEFT_OFFSET || offset > STEER_RIGHT_OFFSET)) ||
      (action == 3 && (offset < 0 || offset > 180)) ||
      ((action == 1 || action == 2) && requested == Stop)) {
    return reply(req, "400 Bad Request", "无效指令");
  }
  const uint32_t now = millis();
  bool accepted = false;
  const char *response = "OK";
  int edge = 0;
  bool includeReadout = false;
  SteerReadout view;
  const char *rejection = "连接已切换，请刷新网页";
  portENTER_CRITICAL(&commandLock);
  if (id == sessionId && id != 0 && seq > lastSeq) {
    lastSeq = seq;
    expireCommand(now);
    rejection = motion == Stop ? stopReason : "当前模式不接受该指令";
    if (action == 0) {                     // 松手 / 停车
      motion = Stop;
      manualFire = 0;
      stopReason = "已手动停车";
      accepted = true;
    } else if (action == 1 && requested == MarkerAuto && !panReady) {
      rejection = "云台初始化失败，模式 2 未启动";
    } else if (action == 1 && motion != SteerTest &&
               (requested != SteerTest || motion == Stop)) {
      motion = static_cast<Motion>(requested);
      manualFire = 0;
      startSeq = seq;
      startAt = now;
      edgeCommand = 0;
      steerReadout = SteerReadout{};
      testOffset = 0;
      requestedSpeed = max(speed, DRIVE_PWM_MIN);
      gapPercent = gapAdjustment;
      bendPercent = bendAdjustment;
      if (motion == Auto) { normalP = pGain; normalD = dGain; }
      if (motion == MarkerAuto) {
        infraredP = pGain; infraredD = dGain; infraredCorner = cornerPwm;
        crossCode = xCode;
        capCode = cCode;
        crossAdvance = xMs;
        capAdvance = cMs;
        frontIrEnabled = front == 1;
      }
      markerStatus = "模式 2 · 正在循迹";
      normalStatus = "正在循迹";
      lastCommand = now;
      accepted = true;
    } else if (action == 2 && motion == requested) {
      if (motion == SteerTest) testOffset = offset;
      if (isAuto(motion)) {
        requestedSpeed = max(speed, DRIVE_PWM_MIN);
        edge = edgeCommand;
        gapPercent = gapAdjustment;
        bendPercent = bendAdjustment;
      }
      if (motion == MarkerAuto) { infraredP = pGain; infraredD = dGain; infraredCorner = cornerPwm; response = markerStatus; }
      if (motion == Auto) { normalP = pGain; normalD = dGain; response = normalStatus; }
      lastCommand = now;
      accepted = true;
    } else if (action == 3 || action == 4) {
      if (!panReady) rejection = "云台初始化失败";
      else if (motion != Stop) rejection = "先停车，再手动操作云台或红外";
      else {
        if (action == 3) manualPan = offset;
        else manualFire = uint8_t(offset);
        accepted = true;
      }
    }
  }
  if (!accepted && id != sessionId && motion == Stop) rejection = stopReason;
  if (id == sessionId && id != 0 && action == 2 && isAuto(static_cast<Motion>(requested))) {
    view = steerReadout;
    includeReadout = true;
  }
  portEXIT_CRITICAL(&commandLock);
  char label[100];
  if (accepted && edge) {
    snprintf(label, sizeof label, "正在循迹 · 6、7 压线 · 油门指令 %d%%", edge);
    response = label;
  }
  const char *status = accepted ? "200 OK" : "409 Conflict";
  const char *body = accepted ? response : rejection;
  if (includeReadout) {
    char report[237];
    snprintf(report, sizeof report, "%s\n%d,%d,%d,%d", body, view.pulse, int(view.gapRecorded),
             view.gapMask, view.gapOffset);
    return reply(req, status, report);
  }
  return reply(req, status, body);
}

bool addRoute(httpd_handle_t server, const char *path, httpd_method_t method,
              esp_err_t (*fn)(httpd_req_t *)) {
  httpd_uri_t route{};
  route.uri = path;
  route.method = method;
  route.handler = fn;
  return httpd_register_uri_handler(server, &route) == ESP_OK;
}

void setup() {
  Serial.begin(115200);
  for (auto pin : LINE) pinMode(pin, INPUT);
  const uint8_t pins[] = {RIGHT_IN1, RIGHT_IN2, LEFT_IN1, LEFT_IN2};
  for (auto pin : pins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  // 0～3 给电机，4 给转向舵机，20 kHz 和 50 Hz 不共用定时器。
  for (uint8_t i = 0; i < 4; ++i) {
    if (!ledcAttachChannel(pins[i], 20000, 8, i)) {
      Serial.println("Motor PWM init failed; stopped");
      return;
    }
    ledcWrite(pins[i], 0);
  }
  if (!ledcAttachChannel(STEER_PIN, 50, 14, 4)) {
    Serial.println("Steering PWM init failed; stopped");
    return;
  }
  steer(0);
  panReady = ledcAttachChannel(PAN_PIN, 50, 14, 5); // 与前轮舵机同频，但独立 PWM
  setPan(90);
  Serial1.begin(9600, SERIAL_8N1, IR_RX, IR_TX);
  WiFi.setHostname("v08-car");
  if (!WiFi.mode(WIFI_STA)) {
    Serial.println("Wi-Fi STA init failed; stopped");
    return;
  }
  WiFi.onEvent(onWiFiEvent);
  WiFi.setAutoReconnect(true);
  httpd_handle_t server = nullptr;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.lru_purge_enable = true;
  if (httpd_start(&server, &config) != ESP_OK ||
      !addRoute(server, "/", HTTP_GET, page) ||
      !addRoute(server, "/session", HTTP_POST, claim) ||
      !addRoute(server, "/move", HTTP_POST, command)) {
    if (server) httpd_stop(server);
    Serial.println("Web init failed; stopped");
    return;
  }
  outputsReady = true;
  Serial.print("Joining hotspot: ");
  Serial.println(kWifiSsid);
  WiFi.begin(kWifiSsid, kWifiPassword);
}

void loop() {
  if (!outputsReady) { delay(10); return; }

  portENTER_CRITICAL(&commandLock);
  const uint32_t now = millis();
  expireCommand(now);
  const Motion current = motion;
  const int requestedOffset = testOffset;
  const int speed = requestedSpeed, idlePan = manualPan;
  const uint8_t fire = current == Stop ? manualFire : 0;
  const uint8_t xCode = crossCode, cCode = capCode;
  const int32_t xMs = crossAdvance, cMs = capAdvance;
  const int gapGain = gapPercent, turnGain = bendPercent, pGain = normalP, dGain = normalD;
  const int irP = infraredP, irD = infraredD, irCorner = infraredCorner;
  const bool frontShot = frontIrEnabled;
  manualFire = 0;
  const uint32_t id = sessionId, started = startSeq, beganAt = startAt;
  portEXIT_CRITICAL(&commandLock);

  int power = 0, offset = 0;
  const char *normalState = "正在循迹";
  bool edgePair = false, newGap = false;
  int gapMask = -1, initialGapOffset = 0;
  int pan = idlePan;
  bool autoFire = false;
  uint8_t autoCode = 0;
  static uint32_t markerId = 0, markerStart = 0;
  static bool markerActive = false;
  static int lastMarkerPower = 0;
  if (current != MarkerAuto && markerActive) {
    markerActive = false;
    pan = 90;
    portENTER_CRITICAL(&commandLock);
    if (motion != MarkerAuto && manualPan == idlePan) manualPan = 90;
    portEXIT_CRITICAL(&commandLock);
  }
  // 低速设定时弯道不能反而加速。
  const int corner = min(speed, min(76, max(DRIVE_PWM_MIN, speed - CORNER_PWM_DROP)));
  const int markerPwm = min(corner, 64);
  switch (current) {
    case Forward: power = MANUAL_PWM; break;
    case Back:    power = -MANUAL_PWM; break;
    case Left:    power = MANUAL_PWM; offset = -MANUAL_TURN; break;
    case Right:   power = MANUAL_PWM; offset = MANUAL_TURN; break;
    case Auto: {
      static uint32_t previousId = 0, previousStart = 0, lastLineAt = 0;
      static bool seenLine = false;
      static NormalTrackSteering tracking;
      static GapSteering gap;

      if (id != previousId || started != previousStart) {
        previousId = id;
        previousStart = started;
        tracking = NormalTrackSteering{};
        gap = GapSteering{};
        seenLine = false; // 每次启动独立，不能沿用上一次的方向
      }

      int gapRaw;
      const uint8_t mask = readLine(offset, gapRaw);
      if (mask) {
        gap.line(gapRaw, mask);
        seenLine = true;
        lastLineAt = now;
        const int raw = offset;
        offset = tracking.update(mask, raw, now, turnGain, pGain, dGain);
        edgePair = mask == 0x60;
        power = tracking.power(speed, raw, now);
        if (tracking.hunt && tracking.cornering()) normalState = tracking.hunt > 0 ? "普通循迹 · 右弯抓线" : "普通循迹 · 左弯抓线";
        else if (power < speed) normalState = "普通循迹 · 收油稳线";
      } else if (seenLine && now - lastLineAt < LINE_GRACE_MS) {
        power = tracking.powerOnWhite(speed, now);
        if (tracking.keepOnWhite(now)) {
          offset = tracking.onWhite(now, 0);
          normalState = "普通循迹 · 短暂丢线，保持寻线方向";
          break;
        }
        newGap = !gap.inGap;
        const int gapTarget = gap.blank(now, gapGain);
        offset = tracking.onWhite(now, gapTarget);
        if (newGap) { gapMask = gap.latestMask; initialGapOffset = gapTarget; }
        normalState = offset ? "空白 · 短补舵后回正" : "空白 · 已回正";
      } else if (!seenLine && now - beganAt < FIRST_LINE_WAIT_MS) {
        normalState = "等待黑线 · 起步前先停着";
      } else {
        portENTER_CRITICAL(&commandLock);
        if (motion == Auto && sessionId == id && startSeq == started) {
          motion = Stop;
          stopReason = seenLine ? "持续丢线（250 毫秒），已停车" : "起步未检测到黑线，先将灰度模块对准黑线";
        }
        portEXIT_CRITICAL(&commandLock);
      }
      break;
    }
    case MarkerAuto: {
      static InfraredTrackSteering pd;
      static TrackSteering tracking; // 保留电容尾条的原恢复逻辑
      static GapSteering gap;
      if (!markerActive || markerId != id || markerStart != started) {
        markers = MarkerTrack{};
        pd = InfraredTrackSteering{};
        tracking = TrackSteering{};
        gap = GapSteering{};
        lastMarkerPower = 0;
        markerActive = true;
        markerId = id;
        markerStart = started;
      }
      using Phase = MarkerTrack::Phase;
      int gapRaw;
      const uint8_t mask = readLine(offset, gapRaw);
      const bool canChange = now - lastDrivenAt >= REVERSE_PAUSE;
      const auto step = markers.step(mask, now, xMs, cMs, frontShot, lastDirection >= 0 || canChange,
                                     lastDirection <= 0 || canChange);
      const char *state = "模式 2 · 正在循迹";
      const char *fault = nullptr;
      pan = 90;
      const auto crossGap = [&](bool allowRightHold) {
        power = lastMarkerPower ? min(speed, lastMarkerPower) : markerPwm;
        if (allowRightHold && pd.keepOnWhite(now)) {
          pd.resetPD();
          offset = trackToPhysical(pd.applied);
          return true;
        }
        tracking.interrupted();
        newGap = !gap.inGap;
        offset = gap.blank(now, gapGain);
        if (newGap) { gapMask = gap.latestMask; initialGapOffset = offset; }
        tracking.applied = physicalToTrack(offset);
        pd = InfraredTrackSteering{};
        pd.applied = tracking.applied;
        return false;
      };
      switch (step.phase) {
        case Phase::Line: {
          gap.line(gapRaw, mask);
          const int raw = offset;
          edgePair = mask == 0x60;
          offset = pd.update(mask, raw, now, turnGain, irP, irD);
          power = pd.power(speed, raw, now, irCorner);
          if (pd.hunt && pd.cornering()) state = pd.hunt > 0 ? "模式 2 · 右弯抓线" : "模式 2 · 左弯抓线";
          lastMarkerPower = power;
          break;
        }
        case Phase::Straight:
          gap = GapSteering{};
          pd = InfraredTrackSteering{};
          tracking = TrackSteering{};
          offset = 0;
          power = markerPwm;
          state = "模式 2 · 正在判断标志";
          break;
        case Phase::Blank:
          if (crossGap(true)) state = "模式 2 · 右弯 · 短暂丢线，保持舵量";
          else state = offset ? "模式 2 · 空白 · 短补舵后回正" : "模式 2 · 空白 · 回正直行";
          break;
        case Phase::AdvanceCross:
        case Phase::AdvanceCapacitor:
          pd = InfraredTrackSteering{};
          tracking = TrackSteering{};
          gap = GapSteering{};
          lastMarkerPower = 0;
          offset = 0;
          power = step.waitingDirection ? 0 : step.reverse ? -markerPwm : markerPwm;
          if (step.waitingDirection) state = "标志 · 停车等待换向";
          else if (step.phase == Phase::AdvanceCross) state = step.reverse ? "十字 · 正在后退" : "十字 · 正在前移";
          else state = step.reverse ? "电容 · 正在后退" : "电容 · 正在前移";
          break;
        case Phase::Cross:
        case Phase::Capacitor: {
          pd = InfraredTrackSteering{};
          tracking = TrackSteering{};
          gap = GapSteering{};
          lastMarkerPower = 0;
          const bool cross = step.phase == Phase::Cross;
          pan = step.aimSide ? (cross ? 180 : 0) : 90;
          offset = 0;
          state = step.aimSide ? (cross ? "十字 · 转向右靶发射" : "电容 · 转向左靶发射")
                               : (cross ? "十字 · 停车朝正前方发射" : "电容 · 停车朝正前方发射");
          autoFire = step.send;
          autoCode = cross ? xCode : cCode;
          break;
        }
        case Phase::CapRecovery:
          // 尾黑先低速直行；全白按标志动作之后最新的读数短补舵。
          if (!mask) {
            crossGap(false);
          } else {
            gap.line(gapRaw, mask);
            power = markerPwm;
            int bendSign;
            offset = tracking.update(mask, offset, now, bendSign, turnGain);
            if (mask != 0xFF) {
              lastMarkerPower = power;
              pd.applied = physicalToTrack(offset);
            }
          }
          state = "电容 · 正在通过尾条并寻线";
          break;
        case Phase::BlankLimit: fault = "空白连续 5 秒，已保护停车"; break;
      }
      portENTER_CRITICAL(&commandLock);
      if (motion == MarkerAuto && sessionId == id && startSeq == started) {
        markerStatus = state;
        if (fault) { motion = Stop; stopReason = fault; }
      } else {
        power = 0;
        autoFire = false;
        pan = 90;
      }
      portEXIT_CRITICAL(&commandLock);
      break;
    }
    case SteerTest: offset = requestedOffset; break; // power 留在 0，只动前轮
    case Stop: break;
  }
  if (power == 0) motor(0, now); // 松手/丢线先切电机，再回正
  steer(offset);
  setPan(pan);
  if (autoFire || fire) {
    portENTER_CRITICAL(&commandLock);
    const bool valid = sessionId == id && motion == current && startSeq == started && lastSeq >= started;
    portEXIT_CRITICAL(&commandLock);
    if (valid) {
      const bool sent = sendIr(autoFire ? autoCode : fire);
      Serial.println(sent ? "IR UART command sent" : "IR UART write failed");
    }
  }
  // RX 接回原模块。清理串口接收区，不把收到串口数据冒充目标命中。
  for (int n = 0; n < 16 && Serial1.available(); ++n) Serial1.read();
  if (power != 0) motor(power, now);
  if (isAuto(current)) {
    portENTER_CRITICAL(&commandLock);
    if (sessionId == id && startSeq == started) {
      const bool running = motion == current;
      steerReadout.pulse = running ? steeringPulse(offset) : STEER_CENTER;
      if (newGap && running) {
        steerReadout.gapRecorded = true;
        steerReadout.gapMask = gapMask;
        steerReadout.gapOffset = initialGapOffset;
      }
      edgeCommand = edgePair && power > 0 ? uint8_t(power) : 0;
      if (motion == Auto) normalStatus = normalState;
    }
    portEXIT_CRITICAL(&commandLock);
  }
  if (now - lastIpCheck >= 250) {
    lastIpCheck = now;
    const IPAddress ip = WiFi.localIP();
    const uint32_t currentIp = WiFi.status() == WL_CONNECTED ? static_cast<uint32_t>(ip) : 0;
    if (currentIp != shownIp) {
      shownIp = currentIp;
      if (shownIp) {
        Serial.print("Open http://");
        Serial.println(ip);
      } else {
        Serial.println("Hotspot disconnected; waiting to reconnect");
      }
    }
  }
  delay(5);
}
