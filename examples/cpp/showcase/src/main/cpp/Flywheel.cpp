#include "Flywheel.hpp"

#include <algorithm>

wpi::cmd::CommandPtr Flywheel::SpinAt(double rpm) {
  // Ending the command has to stop the motor. raptaboard's rules for motors
  // rely on it.
  return RunEnd([this, rpm] { Control(rpm); }, [this] { m_volts = 0; });
}

wpi::cmd::CommandPtr Flywheel::FollowSetpoint() {
  return RunEnd([this] { Control(m_setpoint.Get()); }, [this] { m_volts = 0; });
}

void Flywheel::Control(double rpm) {
  m_volts = std::clamp(rpm / 500 + (rpm - m_rpm) * 0.01, 0.0, 12.0);
}

/// A pretend motor: 500 rpm for each volt, once it's up to speed.
void Flywheel::SimulationPeriodic() { m_rpm += (m_volts * 500 - m_rpm) * 0.04; }
