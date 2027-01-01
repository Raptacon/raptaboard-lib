#include <atomic>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <catch2/generators/catch_generators.hpp>

#include "Tables.hpp"

// Widgets, placing, Stream Deck keys, files, and the mistakes they catch.
// Tests written by Claude.

using namespace raptaboard;

static constexpr auto RPM = "/Telemetry/Flywheel/rpm";
static constexpr auto SETPOINT = "/Tunables/Flywheel/setpoint";

using Places = std::map<std::string, std::pair<double, double>>;

/// Where every widget of a tab is, in cells.
static Places PlacesIn(const json& tab) {
  Places places;
  for (const auto& each : tab.at("grid_layout").at("containers").get_array()) {
    places[each.at("title").get_string()] = {each.at("x").get_number() / 128,
                                             each.at("y").get_number() / 128};
  }
  return places;
}

static Places PlacesIn(const Page& page) {
  return PlacesIn(ToJson(page).at("tab"));
}

static Places KeysOn(const Page& page, std::string_view model) {
  auto shown = ToJson(page);
  for (const auto& deck : shown.at("decks").get_array()) {
    if (deck.at("deck").at("model").get_string() == model) {
      return PlacesIn(deck);
    }
  }
  return {};
}

static Page Flywheel() {
  Page page{"flywheel", "Flywheel"};
  page.Row(Graph({RPM, SETPOINT}), Gauge(RPM, 0, 6000, {.title = "Now"}));
  page.Deck(Step(SETPOINT, 100));
  return page;
}

namespace {

/// A file that goes away after the test.
struct TemporaryFile {
  TemporaryFile() {
    static std::atomic<int> count = 0;
    path = std::filesystem::temp_directory_path() /
           ("raptaboard-" +
            std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()) +
            "-" + std::to_string(++count) + ".json");
  }
  explicit TemporaryFile(std::string_view text) : TemporaryFile{} {
    std::ofstream{path} << text;
  }
  ~TemporaryFile() { std::filesystem::remove(path); }
  std::filesystem::path path;
};

}  // namespace

TEST_CASE("Mistakes in widgets") {
  constexpr auto ENDLESS = std::numeric_limits<double>::infinity();
  MISTAKE("Did you mean \"Radial Gauge\"", Widget("Radial Guage", RPM));
  MISTAKE("Did you mean \"unit\"",
          Gauge(RPM, 0, 10, {.settings = {{"uint", "rpm"}}}));
  MISTAKE("must be less than", Gauge(RPM, 10, 0));
  MISTAKE("must be less than", Slider(RPM, 5, 5));
  MISTAKE("full path", Text("Telemetry/rpm"));
  MISTAKE("full path", Text("/"));
  MISTAKE("full path", Graph({RPM, "rpm"}));
  MISTAKE("at least one line", Graph(std::vector<Line>{}));
  MISTAKE("needs a topic", Widget("Graph"));
  MISTAKE("doesn't show a topic", Widget("Label", "/a"));
  MISTAKE("can't show a string", Heading("/a", {.dataType = "string"}));
  MISTAKE("can't show a struct:ArmState",
          Table("/a", {.dataType = "struct:ArmState"}));
  MISTAKE("more than 0", Text(RPM, {.size = {0, 1}}));
  MISTAKE("more than 0", Text(RPM, {.size = {1}}));
  MISTAKE("less than 0", Text(RPM, {.at = {-1, 0}}));
  MISTAKE("can be sent", Gauge(RPM, 0, ENDLESS));
  MISTAKE("can't be 0", Step(SETPOINT, 0));
  MISTAKE("at least one", Choices(SETPOINT, {}));
  MISTAKE("A key writes", SetKey(SETPOINT, json::array(1), "List"));
  CHECK_THROWS_AS(Text("/"), PageError);
}

TEST_CASE("A plugin's settings aren't checked") {
  Widget dial{"plugin:My Dial", "/a", {.settings = {{"anything", 1}}}};
  CHECK(detail::Access::Data(dial).settings.at("anything").get_int() == 1);
}

TEST_CASE("Rows go below the tallest widget") {
  Page page{"p", "P"};
  page.Row(Label("a", {.size = {2, 1}}), Label("b", {.size = {1, 3}}));
  page.Row(Label("c"), Label("d", {.at = {5, 4}}), Label("e"));
  CHECK(PlacesIn(page) == Places{{"a", {0, 0}},
                                 {"b", {2, 0}},
                                 {"c", {0, 3}},
                                 {"d", {5, 4}},
                                 {"e", {2, 3}}});
}

TEST_CASE("Mistakes in pages") {
  Page page{"p", "P"};
  page.Row(Label("a"));
  MISTAKE("is on top of \"a\"", page.Row(Label("b", {.at = {1, 0}})));
  MISTAKE("title", Page("p", " "));
  auto id = GENERATE("", "Has Space", "UPPER", "-x", "a/b");
  MISTAKE("Page id", Page(id, "P"));
  MISTAKE("Page id", Page(std::string(65, 'x'), "P"));
}

TEST_CASE("Keys are arranged for every model") {
  Page page{"p", "P"};
  page.Row(Label("x"));
  page.Deck(Choices(SETPOINT, {{"Off", 0}, {"Slow", 1}, {"Fast", 2}}),
            Step(SETPOINT, 1), Step(SETPOINT, -1));
  CHECK(ToJson(page).at("decks").get_array().size() ==
        detail::catalog::Decks().size());
  CHECK(KeysOn(page, "mini") == Places{{"Off", {0, 0}},
                                       {"Slow", {1, 0}},
                                       {"Fast", {2, 0}},
                                       {"+1", {0, 1}},
                                       {"-1", {1, 1}}});
  CHECK(KeysOn(page, "mk2")["-1"] == std::pair{4.0, 0.0});
  page.DeckFor("xl", Label("b"), Label("a", {.at = {0, 0}}));
  CHECK(KeysOn(page, "xl") == Places{{"a", {0, 0}}, {"b", {1, 0}}});
  CHECK(KeysOn(page, "mk2").size() == 5);  // the others stay
}

TEST_CASE("The last optional keys are left off a small deck") {
  Page page{"p", "P"};
  page.Row(Label("x"));
  page.Deck(Label("1"), Label("2"), Label("3"), Label("4"), Label("5"),
            Label("keep", {.optional = true}),
            Gauge(RPM, 0, 1, {.size = {2, 2}, .optional = true}));
  CHECK(KeysOn(page, "mk2").contains("rpm"));
  CHECK_FALSE(KeysOn(page, "mini").contains("rpm"));
  CHECK(KeysOn(page, "mini").contains("keep"));
}

TEST_CASE("Mistakes on a deck") {
  Page page{"p", "P"};
  page.Row(Label("x"));
  MISTAKE("fit on the mini",
          page.Deck(Label("1"), Label("2"), Label("3"), Label("4"), Label("5"),
                    Label("6"), Label("7")));
  CHECK_FALSE(ToJson(page).contains("decks"));  // nothing is left half done
  MISTAKE("mk3", page.DeckFor("mk3", Label("a")));
  MISTAKE("don't fit", page.DeckFor("xl", Label("a", {.at = {0, 0}}),
                                    Label("b", {.at = {0, 0}})));
  MISTAKE("at least one key", page.Deck());
}

TEST_CASE("A saved page opens again") {
  TemporaryFile file;
  Flywheel().Save(file.path);
  auto layout = Parse(ReadFile(file.path.string()));
  CHECK(layout.at("version").get_number() == 1);
  CHECK(layout.at("grid_size").get_number() == 128);
  CHECK(layout.at("tabs").at(1).at("name").get_string() ==
        "Deck: Flywheel (mk2)");

  auto page = Page::FromFile(file.path, "again");
  CheckSame("tab", ToJson(Flywheel()).at("tab"), ToJson(page).at("tab"));
  page.Row(Label("New"));
  CHECK(PlacesIn(page)["New"] == std::pair{0.0, 3.0});
  MISTAKE("Can't write", page.Save("/no/such/folder/page.json"));
  MISTAKE("Can't read", Page::FromFile("/no/such/folder/page.json", "x"));
}

TEST_CASE("A file with several tabs needs a name") {
  TemporaryFile file{R"({"tabs": [
    {"name": "A", "grid_layout": {"layouts": [], "containers": []}},
    {"name": "B", "grid_layout": {"layouts": [], "containers": []}}]})"};
  MISTAKE("one of: A, B", Page::FromFile(file.path, "x"));
  MISTAKE("one of: A, B", Page::FromFile(file.path, "x", "C"));
  CHECK(Page::FromFile(file.path, "x", "B").Title() == "B");
}

TEST_CASE("Not a layout file") {
  TemporaryFile file{GENERATE("not json", "[]", "{}",
                              R"({"tabs": [{"name": "A"}]})",
                              R"({"tabs": [3]})")};
  MISTAKE("isn't a raptaboard layout file", Page::FromFile(file.path, "x"));
}

TEST_CASE_METHOD(Tables, "A tab copied from raptaboard") {
  // With a Group, a scale, smaller cells and one widget partly over another.
  TemporaryFile file{R"(
    {"version": 1.0, "grid_size": 64, "tabs": [{"name": "Pit", "scale": 75,
     "grid_layout": {
      "layouts": [{"title": "G", "x": 64.0, "y": 0.0, "width": 128.0,
                   "height": 192.0, "type": "Group",
                   "properties": {"columns": 2, "nothing": null},
                   "children": [{"title": "rpm"}]}],
      "containers": [{"title": "Over", "x": 96.0, "y": 0.0, "width": 128.0,
                      "height": 192.0, "type": "Label", "properties": {}}]}}]}
    )"};
  auto rb = MakeRaptaboard();
  auto page = Page::FromFile(file.path, "pit");
  page.Row(Label("New"));
  rb.Add(page);
  auto tab = Read("/raptaboard/Pages/pit").at("tab");
  CHECK(tab.at("scale").get_number() == 75);
  // Pages always have 128-pixel cells, and what it doesn't know stays.
  CheckSame(R"([{"title": "G", "x": 128, "y": 0, "width": 256, "height": 384,
                 "type": "Group", "properties": {"columns": 2, "nothing": null},
                 "children": [{"title": "rpm"}]}])",
            tab.at("grid_layout").at("layouts"));
  CHECK(PlacesIn(tab) == Places{{"Over", {1.5, 0}}, {"New", {0, 3}}});
}

TEST_CASE_METHOD(Tables, "Adding, changing and removing a page") {
  auto rb = MakeRaptaboard();
  auto page = Flywheel();
  MISTAKE("add a widget", rb.Add(Page{"empty", "Empty"}));
  rb.Remove(page);  // Not there yet: nothing to do.
  rb.Add(page);
  auto copy = page;
  copy.Row(Label("New"));
  rb.Add(page);  // A copy is the same page.
  constexpr auto TOPIC = "/raptaboard/Pages/flywheel";
  CHECK(m_nt.GetTopic(TOPIC).GetTypeString() == "json");
  CHECK(PlacesIn(Read(TOPIC).at("tab")).contains("New"));
  MISTAKE("already another page", rb.Add(Flywheel()));
  rb.Remove(Flywheel());
  CHECK(Exists(TOPIC));  // not the one that's there
  rb.Remove(copy);
  CHECK_FALSE(Exists(TOPIC));
  rb.Add(page);
  CHECK(Exists(TOPIC));
}

TEST_CASE_METHOD(Tables, "Showing a page") {
  auto rb = MakeRaptaboard();
  auto page = Flywheel();
  auto asked = m_nt.GetStringTopic("/Elastic/SelectedTab")
                   .Subscribe("", {.sendAll = true, .keepDuplicates = true});
  auto deck = m_nt.GetStringTopic("/raptaboard/Deck/SelectedTab").Subscribe("");
  auto open = m_nt.GetStringTopic("/raptaboard/OpenPage").Publish();
  MISTAKE("add the page before", rb.SelectTab(page));
  rb.Add(page);
  rb.SelectTab(page);
  rb.SelectTab(page);
  rb.SelectTab("Climb");
  rb.SelectTab(2);
  std::vector<std::string> names;
  for (const auto& each : asked.ReadQueue()) {
    names.push_back(each.value);
  }
  std::string itself = "/raptaboard/Pages/flywheel";
  CHECK(names == std::vector<std::string>{itself, itself, "Climb", "2"});
  rb.SelectDeckTab("Deck: One");
  CHECK(deck.Get() == "Deck: One");

  CHECK_FALSE(rb.OpenPage());
  open.Set("flywheel");
  CHECK(rb.OpenPage() == page);
  open.Set("another robot's");
  CHECK_FALSE(rb.OpenPage());
  open.Set("flywheel");
  rb.Remove(page);
  CHECK_FALSE(rb.OpenPage());
}

TEST_CASE("Mistakes with nothing close to suggest") {
  CHECK_THROWS_WITH(Widget("Xylophone", RPM),
                    "raptaboard has no widget \"Xylophone\".");
  MISTAKE("can't show a double topic, only: a table",
          Widget("Alerts", "/a", {.dataType = "double"}));
}

TEST_CASE("What a plugin shows isn't checked") {
  Widget dial{"plugin:My Dial", "/a", {.dataType = "struct:Mine"}};
  CHECK(detail::Access::Data(dial).settings.at("data_type").get_string() ==
        "struct:Mine");
  MISTAKE("needs a topic", Widget("plugin:My Dial"));
}

TEST_CASE("Colors") {
  auto color = [](const detail::json& value) {
    auto light = Light("/a", {.settings = {{"true_color", value}}});
    return detail::Access::Data(light).settings.at("true_color");
  };
  CHECK(color("#00ff10").get_int() == 0xFF00FF10);
  CHECK(color(4278190080LL).get_int() == 4278190080LL);
  // Not a color we know: raptaboard decides.
  for (std::string text : {"red", "#FFF", "1234567", "#GG0000"}) {
    INFO(text);
    CHECK(color(text).get_string() == text);
  }
}

TEST_CASE("What a key can write") {
  for (const auto& value :
       {detail::json{1.5}, detail::json{true}, detail::json{"slow"}}) {
    auto key = SetKey(SETPOINT, value, "Key");
    CheckSame("", value,
              detail::Access::Data(key).settings.at("deck_action").at("value"));
  }
}

TEST_CASE("Widgets that only touch aren't on top of each other") {
  Page page{"p", "P"};
  page.Row(Label("middle", {.size = {2, 2}, .at = {2, 2}}));
  page.Row(Label("left", {.size = {2, 2}, .at = {0, 2}}),
           Label("right", {.size = {2, 2}, .at = {4, 2}}),
           Label("above", {.size = {2, 2}, .at = {2, 0}}),
           Label("below", {.size = {2, 2}, .at = {2, 4}}));
  MISTAKE("is on top of \"middle\"",
          page.Row(Label("over", {.size = {1, 1}, .at = {3, 3}})));
  MISTAKE("less than 0", Label("x", {.at = {0, -1}}));
}

TEST_CASE("A file with only what it has to have") {
  TemporaryFile file{R"({"tabs": [{"name": "A", "grid_layout": {
    "containers": [{"title": "W", "x": 128, "y": 0, "width": 128,
                    "height": 128, "type": "Label"}]}}]})"};
  auto page = Page::FromFile(file.path, "a");
  CHECK(PlacesIn(page) == Places{{"W", {1, 0}}});
}
