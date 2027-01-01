package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Widgets.*;
import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.function.Executable;
import org.junit.jupiter.api.io.TempDir;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import org.wpilib.networktables.PubSubOption;

/** Widgets, placing, Stream Deck keys, files, and the mistakes they catch. */
// Tests written by Claude.
class PageTest extends Tables {
  private static final String RPM = "/Telemetry/Flywheel/rpm";
  private static final String SETPOINT = "/Tunables/Flywheel/setpoint";

  @TempDir Path m_folder;

  static void mistake(String says, Executable make) {
    var error = assertThrows(IllegalArgumentException.class, make);
    assertTrue(error.getMessage().contains(says), error.getMessage());
  }

  /** Where every widget of a tab is, in pixels. */
  private static Map<String, List<Double>> places(Object tab) {
    var places = new TreeMap<String, List<Double>>();
    for (var each : (List<?>) ((Map<?, ?>) ((Map<?, ?>) tab).get("grid_layout")).get("containers")) {
      var widget = (Map<?, ?>) each;
      places.put((String) widget.get("title"), at(pixels(widget.get("x")) / 128, pixels(widget.get("y")) / 128));
    }
    return places;
  }

  private static Map<String, List<Double>> places(Page page) {
    return places(page.toMap().get("tab"));
  }

  private static Map<String, List<Double>> keys(Page page, String model) {
    for (var deck : (List<?>) page.toMap().get("decks")) {
      if (((Map<?, ?>) deck).get("deck").equals(Map.of("model", model))) {
        return places(deck);
      }
    }
    return Map.of();
  }

  private static double pixels(Object value) {
    return ((Number) value).doubleValue();
  }

  private static List<Double> at(double column, double row) {
    return List.of(column, row);
  }

  private static Page flywheel() {
    var page = new Page("flywheel", "Flywheel");
    page.row(graph(RPM, line(SETPOINT)), gauge(RPM, 0, 6000).title("Now"));
    page.deck(step(SETPOINT, 100));
    return page;
  }

  @Test
  void mistakesInWidgets() {
    mistake("Did you mean \"Radial Gauge\"", () -> widget("Radial Guage", RPM));
    mistake("Did you mean \"unit\"", () -> gauge(RPM, 0, 10).setting("uint", "rpm"));
    mistake("must be less than", () -> gauge(RPM, 10, 0));
    mistake("must be less than", () -> slider(RPM, 5, 5));
    mistake("full path", () -> text("Telemetry/rpm"));
    mistake("full path", () -> text("/"));
    mistake("needs a topic", () -> widget("Graph"));
    mistake("doesn't show a topic", () -> widget("Label", "/a"));
    mistake("can't show a string", () -> heading("/a").dataType("string"));
    mistake("can't show a struct:ArmState", () -> table("/a").dataType("struct:ArmState"));
    mistake("more than 0", () -> text(RPM).size(0, 1));
    mistake("less than 0", () -> text(RPM).at(-1, 0));
    mistake("can't be sent", () -> text(RPM).setting("unit", new Object()));
    mistake("can be sent", () -> gauge(RPM, 0, Double.POSITIVE_INFINITY));
    mistake("can't be 0", () -> step(SETPOINT, 0));
    mistake("at least one", () -> choices(SETPOINT));
    mistake("A key writes", () -> setKey(SETPOINT, List.of(1), "List"));
  }

  @Test
  void aPluginsSettingsArentChecked() {
    assertEquals(1, widget("plugin:My Dial", "/a").setting("anything", 1).m_settings.get("anything"));
  }

  @Test
  void rowsGoBelowTheTallestWidget() {
    var page = new Page("p", "P");
    page.row(label("a").size(2, 1), label("b").size(1, 3));
    page.row(label("c"), label("d").at(5, 4), label("e"));
    assertEquals(
        Map.of("a", at(0, 0), "b", at(2, 0), "c", at(0, 3), "d", at(5, 4), "e", at(2, 3)), places(page));
  }

  @Test
  void mistakesInPages() {
    var page = new Page("p", "P");
    page.row(label("a"));
    mistake("is on top of \"a\"", () -> page.row(label("b").at(1, 0)));
    mistake("title", () -> new Page("p", " "));
  }

  @ParameterizedTest
  @ValueSource(strings = {"", "Has Space", "UPPER", "-x", "a/b"})
  void badIds(String id) {
    mistake("Page id", () -> new Page(id, "P"));
  }

  @Test
  void aWidgetChangedLaterDoesntChangeThePage() {
    var page = new Page("p", "P");
    var hello = label("a");
    page.row(hello);
    hello.title("b");
    assertEquals(Map.of("a", at(0, 0)), places(page));
  }

  @Test
  void keysAreArrangedForEveryModel() {
    var page = new Page("p", "P");
    page.row(label("x"));
    page.deck(
        choices(SETPOINT, choice("Off", 0), choice("Slow", 1), choice("Fast", 2)),
        step(SETPOINT, 1),
        step(SETPOINT, -1));
    assertEquals(Catalog.DECKS.size(), ((List<?>) page.toMap().get("decks")).size());
    assertEquals(
        Map.of("Off", at(0, 0), "Slow", at(1, 0), "Fast", at(2, 0), "+1", at(0, 1), "-1", at(1, 1)),
        keys(page, "mini"));
    assertEquals(at(4, 0), keys(page, "mk2").get("-1"));
    page.deckFor("xl", label("b"), label("a").at(0, 0));
    assertEquals(Map.of("a", at(0, 0), "b", at(1, 0)), keys(page, "xl"));
    assertEquals(5, keys(page, "mk2").size(), "the others stay");
  }

  @Test
  void theLastOptionalKeysAreLeftOffASmallDeck() {
    var page = new Page("p", "P");
    page.row(label("x"));
    page.deck(
        label("1"), label("2"), label("3"), label("4"), label("5"),
        label("keep").optional(), gauge(RPM, 0, 1).size(2, 2).optional());
    assertTrue(keys(page, "mk2").containsKey("rpm"));
    assertFalse(keys(page, "mini").containsKey("rpm"));
    assertTrue(keys(page, "mini").containsKey("keep"));
  }

  @Test
  void mistakesOnADeck() {
    var page = new Page("p", "P");
    page.row(label("x"));
    mistake(
        "fit on the mini",
        () ->
            page.deck(
                label("1"), label("2"), label("3"), label("4"), label("5"), label("6"), label("7")));
    assertFalse(page.toMap().containsKey("decks"), "nothing is left half done");
    mistake("mk3", () -> page.deckFor("mk3", label("a")));
    mistake("don't fit", () -> page.deckFor("xl", label("a").at(0, 0), label("b").at(0, 0)));
    mistake("at least one key", page::deck);
  }

  @Test
  void aSavedPageOpensAgain() throws IOException {
    var file = m_folder.resolve("f.json");
    flywheel().save(file);
    var layout = Json.readObject(Files.readString(file));
    assertEquals(List.of(1.0, 128.0), plain(List.of(layout.get("version"), layout.get("grid_size"))));
    var tabs = (List<?>) layout.get("tabs");
    assertEquals("Deck: Flywheel (mk2)", ((Map<?, ?>) tabs.get(1)).get("name"));

    var page = Page.fromFile(file, "again");
    assertEquals(plain(flywheel().toMap().get("tab")), plain(page.toMap().get("tab")));
    page.row(label("New"));
    assertEquals(at(0, 3), places(page).get("New"));
  }

  @Test
  void aFileWithSeveralTabsNeedsAName() throws IOException {
    var file = m_folder.resolve("f.json");
    var tab = "{\"name\": \"%s\", \"grid_layout\": {\"layouts\": [], \"containers\": []}}";
    Files.writeString(
        file, "{\"tabs\": [" + String.format(tab, "A") + "," + String.format(tab, "B") + "]}");
    mistake("one of: A, B", () -> Page.fromFile(file, "x"));
    mistake("one of: A, B", () -> Page.fromFile(file, "x", "C"));
    assertEquals("B", Page.fromFile(file, "x", "B").m_title);
  }

  @ParameterizedTest
  @ValueSource(strings = {"not json", "[]", "{}", "{\"tabs\": [{\"name\": \"A\"}]}", "{\"tabs\": [3]}"})
  void notALayoutFile(String contents) throws IOException {
    var file = m_folder.resolve("f.json");
    Files.writeString(file, contents);
    mistake("isn't a raptaboard layout file", () -> Page.fromFile(file, "x"));
  }

  /** With a Group, a scale, smaller cells and one widget partly over another, as "Copy as page" gives. */
  @Test
  void aTabCopiedFromRaptaboard() throws IOException {
    var child =
        "{\"title\": \"rpm\", \"x\": 0.0, \"y\": 0.0, \"width\": 128.0, \"height\": 128.0, \"type\": \"Text Display\"}";
    var file = m_folder.resolve("f.json");
    Files.writeString(
        file,
        """
        {"version": 1.0, "grid_size": 64, "tabs": [{"name": "Pit", "scale": 75, "grid_layout": {
          "layouts": [{"title": "G", "x": 64.0, "y": 0.0, "width": 128.0, "height": 192.0, "type": "Group",
                       "properties": {"columns": 2, "nothing": null}, "children": [%s]}],
          "containers": [{"title": "Over", "x": 96.0, "y": 0.0, "width": 128.0, "height": 192.0, "type": "Label",
                          "properties": {}}]}}]}
        """
            .formatted(child));
    var rb = raptaboard();
    var page = Page.fromFile(file, "pit");
    page.row(label("New"));
    rb.add(page);
    var tab = (Map<?, ?>) read("/raptaboard/Pages/pit").get("tab");
    assertEquals(75L, tab.get("scale"));
    var group = (Map<?, ?>) ((List<?>) ((Map<?, ?>) tab.get("grid_layout")).get("layouts")).get(0);
    // Pages always have 128-pixel cells; what's inside a Group is measured on its own.
    assertEquals(List.of(128.0, 256.0, 384.0), plain(List.of(group.get("x"), group.get("width"), group.get("height"))));
    assertEquals(plain(List.of(Json.readObject(child))), plain(group.get("children")));
    assertTrue(((Map<?, ?>) group.get("properties")).containsKey("nothing"), "what it doesn't know stays");
    assertEquals(Map.of("Over", at(1.5, 0), "New", at(0, 3)), places(tab));
  }

  @Test
  void addingChangingAndRemoving() {
    var rb = raptaboard();
    var page = flywheel();
    mistake("add a widget", () -> rb.add(new Page("empty", "Empty")));
    rb.remove(page); // Not there yet: nothing to do.
    rb.add(page);
    page.row(label("New"));
    rb.add(page);
    var topic = m_nt.getStringTopic("/raptaboard/Pages/flywheel");
    assertEquals("json", topic.getTypeString());
    assertTrue(places(read("/raptaboard/Pages/flywheel").get("tab")).containsKey("New"));
    mistake("already another page", () -> rb.add(flywheel()));
    rb.remove(flywheel());
    assertTrue(topic.exists(), "not the one that's there");
    rb.remove(page);
    assertFalse(topic.exists());
    rb.add(page);
    assertTrue(topic.exists());
  }

  @Test
  void showingAPage() {
    var rb = raptaboard();
    var page = flywheel();
    try (var asked =
            m_nt.getStringTopic("/Elastic/SelectedTab")
                .subscribe("", PubSubOption.KEEP_DUPLICATES, PubSubOption.SEND_ALL);
        var deck =
            m_nt.getStringTopic("/raptaboard/Deck/SelectedTab")
                .subscribe("", PubSubOption.KEEP_DUPLICATES, PubSubOption.SEND_ALL);
        var open = m_nt.getStringTopic("/raptaboard/OpenPage").publish()) {
      mistake("add the page before", () -> rb.selectTab(page));
      rb.add(page);
      rb.selectTab(page);
      rb.selectTab(page);
      rb.selectTab("Climb");
      rb.selectTab(2);
      var itself = "/raptaboard/Pages/flywheel";
      assertArrayEquals(new String[] {itself, itself, "Climb", "2"}, asked.readQueueValues());
      rb.selectDeckTab("Deck: One");
      assertArrayEquals(new String[] {"Deck: One"}, deck.readQueueValues());

      assertTrue(rb.openPage().isEmpty());
      open.set("flywheel");
      assertEquals(page, rb.openPage().orElseThrow());
      open.set("another robot's");
      assertTrue(rb.openPage().isEmpty());
      open.set("flywheel");
      rb.remove(page);
      assertTrue(rb.openPage().isEmpty());
    }
  }
}
