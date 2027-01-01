#pragma once

#include <raptaboard/Raptaboard.hpp>

#include "Feeder.hpp"
#include "Flywheel.hpp"

/// Everything the showcase puts on the dashboard: one page, two checklists and
/// the menus.
namespace dashboard {

/// The controller's number in the Driver Station.
constexpr int OPERATOR = 0;

/// Sliders, a graph, Stream Deck keys, and a button that spins the flywheel
/// while this page is open.
raptaboard::Page FlywheelPage(raptaboard::Raptaboard& rb, Flywheel& flywheel,
                              Feeder& feeder);

/// For after the feeder was repaired.
raptaboard::Checklist FeederList(Feeder& feeder);

/// One of every kind of step.
raptaboard::Checklist AfterMatchList(Flywheel& flywheel,
                                     const raptaboard::Checklist& feeder,
                                     const raptaboard::Page& page);

/// What people want whatever tab is open.
void AddMenus(raptaboard::Raptaboard& rb);

}  // namespace dashboard
