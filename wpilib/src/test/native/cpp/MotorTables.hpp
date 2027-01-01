#pragma once

// Gives each test WPILib's real command scheduler, and a simulated Driver
// Station with one controller. Written by Claude.

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wpi/commands2/CommandPtr.hpp>
#include <wpi/commands2/CommandScheduler.hpp>
#include <wpi/commands2/FunctionalCommand.hpp>
#include <wpi/commands2/SubsystemBase.hpp>
#include <wpi/driverstation/Gamepad.hpp>
#include <wpi/driverstation/RobotState.hpp>
#include <wpi/event/EventLoop.hpp>
#include <wpi/simulation/DriverStationSim.hpp>
#include <wpi/simulation/GamepadSim.hpp>

#include "Tables.hpp"
#include "raptaboard/CommandsV2.hpp"

namespace raptaboard {

using DsSim = wpi::sim::DriverStationSim;
using Mode = wpi::hal::RobotMode;

constexpr wpi::units::second_t LOOP = 20_ms;
constexpr auto CLEAR_AND_ENABLE =
    "1. Check that everyone is clear of the robot\n"
    "2. Click Enable in the Driver Station";
constexpr auto PICK_UTILITY =
    "1. Pick Utility mode in the Driver Station\n"
    "2. Check that everyone is clear of the robot\n"
    "3. Click Enable in the Driver Station";
constexpr auto ON_THE_FIELD =
    "Motors can't be tested on the field: the FMS is connected";

/// Its motor does what the command that runs says, and nothing after that.
class Mechanism : public wpi::cmd::SubsystemBase {
 public:
  explicit Mechanism(std::string_view name) : SubsystemBase{name} {
    SetDefaultCommand(Go("default"));
  }

  wpi::cmd::CommandPtr Go(
      const std::string& output,
      std::function<bool()> isDone = [] { return false; }) {
    return RunWith(
               [this, output] {
                 m_output = output;
                 --m_left;
               },
               std::move(isDone))
        .WithName(output);
  }

  /// One that ends by itself.
  wpi::cmd::CommandPtr GoFor(const std::string& output, int loops) {
    return Go(output, [this] { return m_left <= 0; })
        .BeforeStarting([this, loops] { m_left = loops; })
        .WithName(output);
  }

  /// One that fails while it runs. It counts how often it ended.
  wpi::cmd::CommandPtr Bad(int& ends) {
    return RunWith(
               [this] {
                 m_output = "bad";
                 throw std::runtime_error("no such motor");
               },
               [] { return false; })
        .FinallyDo([&ends] { ++ends; });
  }

  std::string m_output = "nothing";

 private:
  wpi::cmd::CommandPtr RunWith(std::function<void()> execute,
                               std::function<bool()> isDone) {
    return wpi::cmd::FunctionalCommand{[] {},
                                       std::move(execute),
                                       [this](bool) { m_output = "stopped"; },
                                       std::move(isDone),
                                       {this}}
        .ToPtr();
  }

  int m_left = 0;
};

class MotorTables : public Tables {
 public:
  MotorTables() {
    wpi::RobotState::ObserveUserProgramStarting();
    DsSim::ResetData();
    DsSim::SetDsAttached(true);
    wpi::sim::AlertSim::ResetData();
    m_scheduler.Enable();
    PlugIn(true);
  }

  ~MotorTables() {
    m_scheduler.CancelAll();
    m_scheduler.GetDefaultButtonLoop()->Clear();
    m_rb.reset();
    m_scheduler.UnregisterAllSubsystems();
    DsSim::ResetData();
    DsSim::NotifyNewData();
    wpi::sim::AlertSim::ResetData();
  }

  /// It stays until the test has ended, as the scheduler keeps it.
  Mechanism& Make(std::string_view name) {
    m_mechanisms.push_back(std::make_unique<Mechanism>(name));
    return *m_mechanisms.back();
  }

  /// What TimedRobot does each loop, in the order the docs say.
  void Loop() {
    m_now += LOOP;
    DsSim::NotifyNewData();
    m_scheduler.Run();
    if (m_updates) {
      m_rb->Update();
    }
  }

  void Loops(int count) {
    for (int i = 0; i < count; ++i) {
      Loop();
    }
  }

  void WaitFor(wpi::units::second_t time) {
    Loops(static_cast<int>(std::lround((time / LOOP).value())));
  }

  /// Enabled, off the field.
  void SetMode(Mode mode, bool isEnabled = true, bool hasFms = false) {
    DsSim::SetRobotMode(mode);
    DsSim::SetFmsAttached(hasFms);
    DsSim::SetEnabled(isEnabled);
    Loops(2);
  }

  void PlugIn(bool isThere) {
    m_pad.SetButtonsAvailable(isThere ? 0x7FFF : 0);
    m_pad.SetAxesAvailable(isThere ? 0x3F : 0);
    m_pad.SetPOVsAvailable(isThere ? 1 : 0);
  }

  /// Holds A, on controller 0.
  void HoldA(bool isDown) {
    m_pad.SetFaceDownButton(isDown);
    Loops(2);
  }

  void HoldB(bool isDown) {
    m_pad.SetFaceRightButton(isDown);
    Loops(2);
  }

  /// A normal button of the robot's own.
  static std::function<bool()> Normal(Button button) {
    auto pad = std::make_shared<wpi::Gamepad>(0);
    return [pad, button] { return pad->GetButton(button); };
  }

  /// The phase and message of what the robot says on a topic.
  void Says(std::string_view topic, std::string_view phase,
            std::string_view message) {
    auto says = Read(topic);
    CHECK(detail::TextIn(says, "phase").value_or("") == phase);
    CHECK(detail::TextIn(says, "message").value_or("") == message);
  }

  const ControllerButton a{0, Button::FACE_DOWN};
  const ControllerButton b{0, Button::FACE_RIGHT};

  wpi::cmd::CommandScheduler& m_scheduler =
      wpi::cmd::CommandScheduler::GetInstance();
  std::vector<std::unique_ptr<Mechanism>> m_mechanisms;
  wpi::sim::GamepadSim m_pad{0};
  std::optional<Raptaboard> m_rb;
  /// Whether the robot's code calls Update.
  bool m_updates = true;
};

}  // namespace raptaboard
