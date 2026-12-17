#pragma once
#include <stdint.h>

// 0xFF = 八路全黑，0x00 = 八路全白，其余交给普通循迹。
class MarkerTrack {
 public:
  static constexpr uint32_t StableMs = 20;
  static constexpr uint32_t RearmMs = 50;
  static constexpr uint32_t BlankLimitMs = 5000;
  static constexpr uint32_t MarkBlackMaxMs = 2000; // 过宽黑带不当作标志，不停车
  static constexpr uint32_t CenterWaitMs = 150;
  static constexpr uint32_t BeforeTurnMs = 160;
  static constexpr uint32_t ServoWaitMs = 700;
  static constexpr uint32_t PauseMs = 2000;
  enum class Phase { Line, Straight, Blank, AdvanceCross, AdvanceCapacitor, Cross, Capacitor, CapRecovery, BlankLimit };
  struct Output {
    Phase phase;
    bool send = false;
    bool home = false;
    bool aimSide = false;
    bool reverse = false;
    bool waitingDirection = false;
  };

  Output step(uint8_t mask, uint32_t now, int32_t crossAdvance, int32_t capAdvance, bool frontShot, bool forwardReady = true, bool reverseReady = true) {
    const uint8_t sample = mask == 0 ? 0 : (mask == 0xFF ? 2 : 1);
    if (!haveSample || sample != kind) {
      kind = sample;
      stableSince = now;
      haveSample = true;
    }
    const uint32_t stableFor = now - stableSince;
    bool home = false;
    if (advancing) {
      const bool ready = advanceReverse ? reverseReady : forwardReady;
      if (!advanceRunning && ready) { advanceRunning = true; advanceAt = now; }
      if (!advanceRunning || now - advanceAt < advanceFor) return movingOutput();
      advancing = false;
      startPause(now, frontShot);
    }
    if (paused) {
      const uint32_t elapsed = now - pausedAt;
      if (shot == Shot::Center && elapsed >= CenterWaitMs) {
        shot = Shot::Quiet;
        shotAt = now;
        return {target, true, false, false}; // 第一帧保持云台正中
      }
      if (shot == Shot::Quiet && now - shotAt >= BeforeTurnMs) {
        shot = Shot::Aiming;
        shotAt = now;
      }
      if (shot == Shot::Aiming && now - shotAt >= ServoWaitMs) {
        shot = Shot::Done;
        return {target, true, false, true};  // 第二帧朝侧靶
      }
      if (shot != Shot::Done || elapsed < PauseMs) {
        return {target, false, false, shot == Shot::Aiming || shot == Shot::Done};
      }
      paused = false;
      home = true;
      if (advanceReverse) {
        skipReverseRepeat = true;
        skipAt = now;
        skipFor = advanceFor + 1500;
        reversedTarget = target;
      }
      advanceReverse = false;
      // 重新起步才开始计空白时间；停着发射的两秒不计入。
      stableSince = now;
      if (target == Phase::Capacitor) {
        recoveringCap = true;
        blank = false;
      }
    }

    if (sample == 0) {
      if (!blank || home) { blank = true; blankAt = now; }
    } else {
      blank = false;  // 任何黑线信号都终止连续全白计时
    }
    // 电容尾黑仍是有效路面，不重复判标志。只对连续全白保留失线保护。
    if (recoveringCap) {
      if (sample == 1 && !home && stableFor >= RearmMs) {
        recoveringCap = false;
        armed = true;
      } else {
        return {blank && now - blankAt >= BlankLimitMs ? Phase::BlankLimit
                                                       : Phase::CapRecovery, false, home};
      }
    }

    if (!armed && sample == 1 && stableFor >= RearmMs && !home) armed = true;

    if (armed && sample == 2 && stableFor >= StableMs && !blackPending) {
      blackPending = true;
      blackAt = stableSince;
    }
    if (blackPending && now - blackAt >= MarkBlackMaxMs) {
      blackPending = false;
      armed = false;
    }
    if (blackPending && sample != 2 && stableFor >= StableMs) {
      // 全黑后的稳定读数才知道是哪种标志。电容不等待最后一段黑。
      target = sample == 0 ? Phase::Capacitor : Phase::Cross;
      blackPending = false;
      armed = false;
      if (skipReverseRepeat && now - skipAt >= skipFor) skipReverseRepeat = false;
      if (skipReverseRepeat && target == reversedTarget) {
        skipReverseRepeat = false;
        if (sample == 0) { recoveringCap = true; return {Phase::CapRecovery}; }
        return {Phase::Line};
      }
      const int32_t moveMs = target == Phase::Cross ? crossAdvance : capAdvance;
      advanceReverse = moveMs < 0;
      advanceFor = uint32_t(advanceReverse ? -moveMs : moveMs);
      if (advanceFor) {
        advancing = true;
        advanceRunning = advanceReverse ? reverseReady : forwardReady;
        advanceAt = now;
        return movingOutput();
      }
      startPause(now, frontShot);
      return {target, false, false, !frontShot};
    }
    if (blank && now - blankAt >= BlankLimitMs) return {Phase::BlankLimit, false, home};
    if (sample == 0) return {Phase::Blank, false, home};
    if (sample == 2 || blackPending) return {Phase::Straight, false, home};
    return {Phase::Line, false, home};
  }

 private:
  Output movingOutput() const {
    return {target == Phase::Cross ? Phase::AdvanceCross : Phase::AdvanceCapacitor,
            false, false, false, advanceReverse, !advanceRunning};
  }
  void startPause(uint32_t now, bool frontShot) {
    paused = true;
    pausedAt = shotAt = now;
    shot = frontShot ? Shot::Center : Shot::Aiming;
  }
  bool haveSample = false, armed = true, blackPending = false;
  bool blank = false, advancing = false, paused = false, recoveringCap = false;
  bool advanceReverse = false, advanceRunning = false, skipReverseRepeat = false;
  uint32_t skipAt = 0, skipFor = 0;
  Phase reversedTarget = Phase::Cross;
  enum class Shot { Center, Quiet, Aiming, Done };
  Shot shot = Shot::Center;
  uint32_t shotAt = 0;
  uint8_t kind = 1;
  uint32_t stableSince = 0, blackAt = 0, blankAt = 0, pausedAt = 0, advanceAt = 0, advanceFor = 0;
  Phase target = Phase::Cross;
};
