#pragma once

#include <string_view>

namespace raptaboard::elastic {

/**
 * Shows a tab of the dashboard. If there's none with this name, nothing
 * changes.
 *
 * @param tabName the tab's name, or its place counted from 0, such as "2"
 */
void SelectTab(std::string_view tabName);

/**
 * Shows a tab of the dashboard. If there are fewer, nothing changes.
 *
 * @param tabIndex the tab's place, counted from 0
 */
void SelectTab(int tabIndex);

}  // namespace raptaboard::elastic

// ElasticLib's own name for it, so code written for that compiles unchanged.
namespace elastic = raptaboard::elastic;
