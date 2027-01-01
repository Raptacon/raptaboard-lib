#include <array>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "Internal.hpp"
#include "raptaboard/Raptaboard.hpp"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

namespace raptaboard::detail {

/// What git says, or nothing if it fails: no git, or no repository.
static std::optional<std::string> Git(const std::string& folder,
                                      const std::string& arguments) {
#ifdef _WIN32
  constexpr auto NOWHERE = "NUL";
#else
  constexpr auto NOWHERE = "/dev/null";
#endif
  auto command =
      std::format("git -C \"{}\" {} 2>{}", folder, arguments, NOWHERE);
  auto git = popen(command.c_str(), "r");
  if (!git) {
    return std::nullopt;
  }
  std::string said;
  std::array<char, 4096> part;
  while (auto size = std::fread(part.data(), 1, part.size(), git)) {
    said.append(part.data(), size);
  }
  return pclose(git) == 0 ? std::optional{Strip(said)} : std::nullopt;
}

std::string CodeFromGit(const std::string& folder) {
  auto branch = Git(folder, "rev-parse --abbrev-ref HEAD");
  auto commit = Git(folder, "rev-parse HEAD");
  // Only files git knows count as changes.
  auto changes = Git(folder, "status --porcelain --untracked-files=no");
  if (!branch || !commit || !changes) {
    return "";
  }
  auto code = commit->substr(0, 7);
  if (*branch != "HEAD") {
    code = std::format("{} @ {}", *branch, code);
  }
  if (!changes->empty()) {
    // git makes the hash: the same edits always give the same one.
    auto edits = Git(folder, std::format("diff HEAD --binary --no-color "
                                         "--no-ext-diff | git -C \"{}\" "
                                         "hash-object --stdin",
                                         folder));
    // raptaboard looks for these words to show it in orange.
    code += std::format(" (uncommitted code {})",
                        edits.value_or("unknown").substr(0, 6));
  }
  return code;
}

/// What the build saved in the robot's program. It's set before main starts.
static std::string& Saved() {
  static std::string code;
  return code;
}

std::string FindCode(bool isReal) {
  return isReal ? Saved() : CodeFromGit(".");
}

}  // namespace raptaboard::detail

raptaboard::SavedCode::SavedCode(std::string_view code) {
  detail::Saved() = code;
}
