#include "raptaboard/elasticlib.h"

#include <string>

#include <wpi/nt/NetworkTableInstance.hpp>
#include <wpi/nt/StringTopic.hpp>

namespace raptaboard::elastic {

void SelectTab(std::string_view tabName) {
  static wpi::nt::StringPublisher publisher =
      wpi::nt::NetworkTableInstance::GetDefault()
          .GetStringTopic("/Elastic/SelectedTab")
          .Publish({.keepDuplicates = true});
  publisher.Set(tabName);
}

void SelectTab(int tabIndex) {
  SelectTab(std::to_string(tabIndex));
}

}  // namespace raptaboard::elastic
