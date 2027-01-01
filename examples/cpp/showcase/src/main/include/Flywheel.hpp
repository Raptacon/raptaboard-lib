#pragma once

#include <wpi/commands2/CommandPtr.hpp>
#include <wpi/commands2/SubsystemBase.hpp>
#include <wpi/tunables/Tunables.hpp>

/**
 * Spins up to a speed, in rpm. Its motor is pretend, so this runs in the
 * simulator with nothing plugged in. On a real robot, the volts would go to a
 * motor controller, and the speed would come from its encoder.
 */
class Flywheel : public wpi::cmd::SubsystemBase {
 public:
  double GetSpeed() const { return m_rpm; }

  wpi::cmd::CommandPtr SpinAt(double rpm);
  wpi::cmd::CommandPtr FollowSetpoint();

  void SimulationPeriodic() override;

 private:
  void Control(double rpm);

  wpi::tunables::Tunable<double> m_setpoint =
      wpi::tunables::Add<double>("Flywheel/setpoint", 2000.0);
  double m_volts = 0;
  double m_rpm = 0;
};
