#pragma once

// Mode 1 only: smooth near center, fast edge capture, slow corner exit.
struct NormalTrackSteering {
  static constexpr int CornerPwm = 70;
  static constexpr int DefaultP = 25, DefaultD = 8, MaxP = 60, MaxD = 30;
  static constexpr uint32_t CenterConfirmMs = 45, StraightConfirmMs = 150, ShortWhiteMs = 75;
  uint32_t lastLineAt = 0, lastTick = 0, centerSince = 0, sameSince = 0;
  bool timed = false, centered = false;
  uint8_t previousMask = 0;
  int hunt = 0, applied = 0, powerQ = 0;
  int filteredErrorQ = 0, slopeQ = 0; // Q6: normalized line error and its rate per ms
  bool haveSlope = false;

  void resetPD() {
    filteredErrorQ = slopeQ = 0;
    haveSlope = false;
  }

  int softTarget(int error, int dt, int p, int d) {
    if (!haveSlope) {
      // Do not differentiate across a lost line, edge override or a new run.
      filteredErrorQ = error * 64;
      slopeQ = 0;
      haveSlope = true;
    } else if (dt) {
      const int previous = filteredErrorQ;
      filteredErrorQ += (error * 64 - filteredErrorQ) * dt / (20 + dt);
      const int measuredSlope = (filteredErrorQ - previous) / dt;
      slopeQ += (measuredSlope - slopeQ) * dt / (30 + dt);
    }
    const int proportional = filteredErrorQ * p / 6400;
    const int derivative = constrain(slopeQ * d / 64, -20, 20);
    return constrain(proportional + derivative, -75, 75);
  }

  bool keepOnWhite(uint32_t now) const {
    return hunt != 0 && now - lastLineAt < ShortWhiteMs;
  }

  int elapsed(uint32_t now) {
    const int dt = int(min(uint32_t(10), timed ? now - lastTick : uint32_t(5)));
    lastTick = now;
    timed = true;
    return dt;
  }

  void followTarget(int target, int dt, int rate) {
    applied += constrain(target - applied, -dt * rate, dt * rate);
  }

  int update(uint8_t mask, int raw, uint32_t now, int turnPercent, int p = DefaultP, int d = DefaultD) {
    const int dt = elapsed(now);
    lastLineAt = now;
    if (mask != previousMask) sameSince = now;
    previousMask = mask;
    const bool middle = mask == 0x08 || mask == 0x10 || mask == 0x18;
    if (middle) {
      if (!centered) centerSince = now;
      centered = true;
    } else {
      centered = false;
    }

    const int limit = STEER_LIMIT * turnPercent / 100;
    const int edge = abs(raw) >= 180 ? (raw > 0 ? 1 : -1) : 0;
    int target = 0, rate = 3;
    if (edge) {
      hunt = edge; // don't filter away actual edge evidence
      resetPD();
      const int magnitude = constrain((abs(raw) - 100) * limit / 255, limit * 2 / 3, limit);
      target = edge * magnitude;
      rate = 12;
    } else {
      int error = raw;
      if (middle) error = mask != 0x18 && now - sameSince >= 45 ? raw * 2 / 3 : 0;
      if (mask == 0xFF) { error = 0; resetPD(); }
      if (hunt) {
        const bool opposite = hunt * raw <= -100;
        const bool recovered = centered && now - centerSince >= CenterConfirmMs;
        if (opposite || recovered || mask == 0xFF) {
          hunt = 0;
          resetPD();
        }
      }
      if (hunt) {
        // A fleeting center reading must not snap the steering to zero.
        const int held = min(limit, max(24, abs(applied) * 3 / 4));
        target = hunt * held;
      } else {
        target = constrain(softTarget(error, dt, p, d), -limit, limit);
      }
    }
    followTarget(target, dt, rate);
    return trackToPhysical(applied);
  }

  int power(int speed, int raw, uint32_t now) {
    // Use the sign and persistence of near-edge evidence, not one probe sample.
    // 3+4 / 5+6 may flicker on a straight; an actual outer-edge capture is immediate.
    const int drift = previousMask == 0xFF ? 2 : raw >= 95 ? 1 : raw <= -95 ? -1 : 0;
    if (drift != pendingDrift) { pendingDrift = drift; driftSince = now; }
    const int outer = raw >= 180 ? 1 : raw <= -180 ? -1 : 0;
    if (outer != pendingOuter) { pendingOuter = outer; outerSince = now; }
    const bool hard = (outer != 0 && now - outerSince >= 10) ||
                      (hardBend && (hunt || abs(applied) > 85));
    hardBend = hard;
    const bool gradual = pendingDrift != 0 && now - driftSince >= 40;
    if (hard || gradual || (!cruising && abs(applied) > 40)) {
      lastSlowAt = now;
      cruising = false;
    } else if (!cruising && powerQ && now - lastSlowAt >= StraightConfirmMs && abs(applied) <= 40) {
      cruising = true;
    }
    if (!powerQ) lastSlowAt = now;
    return applyPower(speed, cruising ? speed : CornerPwm, now, hard);
  }

  bool cornering() const { return hardBend; }

  int powerOnWhite(int speed, uint32_t now) {
    pendingDrift = pendingOuter = 0;
    // Ignore a one- or two-sample dropout only when already cruising on the straight.
    if (cruising && !hunt && abs(applied) <= 40 && now - lastLineAt < 25) {
      previousPowerAt = now;
      powerQ = min(powerQ, speed * 100);
      return powerQ / 100;
    }
    cruising = false;
    lastSlowAt = now;
    return applyPower(speed, DRIVE_PWM_MIN, now, true);
  }

  int onWhite(uint32_t now, int gapPhysical) {
    const int dt = elapsed(now);
    centered = false;
    previousMask = 0;
    resetPD();
    if (!keepOnWhite(now)) {
      hunt = 0;
      followTarget(physicalToTrack(gapPhysical), dt, 3);
    }
    return trackToPhysical(applied);
  }

 private:
  uint32_t previousPowerAt = 0, driftSince = 0, lastSlowAt = 0;
  uint32_t outerSince = 0;
  int pendingDrift = 0, pendingOuter = 0;
  bool cruising = false, hardBend = false;

  int applyPower(int speed, int cap, uint32_t now, bool hard) {
    const int dt = int(min(uint32_t(10), now - previousPowerAt));
    previousPowerAt = now;
    const int goal = min(speed, cap) * 100;
    if (!powerQ || (hard && powerQ > goal)) powerQ = goal;
    else {
      powerQ = min(powerQ, speed * 100); // respect a lowered web limit immediately
      powerQ += constrain(goal - powerQ, -20 * dt, 8 * dt);
    }
    return powerQ / 100;
  }
};
