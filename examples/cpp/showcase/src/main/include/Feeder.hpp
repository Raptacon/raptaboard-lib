#pragma once

#include <wpi/commands2/CommandPtr.hpp>
#include <wpi/commands2/SubsystemBase.hpp>
#include <wpi/hardware/discrete/DigitalInput.hpp>

/// Pushes a ball into the flywheel, past a beam break sensor on DIO 0. Its
/// motor is pretend too.
class Feeder : public wpi::cmd::SubsystemBase {
 public:
  /// The sensor reads false when something is in the beam.
  bool IsBlocked() const { return !m_beam.Get(); }

  bool IsRunning() const { return m_running; }

  wpi::cmd::CommandPtr Feed() {
    return StartEnd([this] { m_running = true; },
                    [this] { m_running = false; });
  }

 private:
  wpi::DigitalInput m_beam{0};
  bool m_running = false;
};
