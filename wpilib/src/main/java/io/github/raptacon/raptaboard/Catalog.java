package io.github.raptacon.raptaboard;

import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.charset.StandardCharsets;
import java.util.Collection;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * What raptaboard can show: its widgets, their settings and the Stream Decks, from raptaboard's own {@code catalog.json}.
 * It checks the names in robot code, and suggests the right one after a typo.
 */
final class Catalog {
  /** A Stream Deck model's keys. */
  record Deck(int columns, int rows) {}

  private record Kind(boolean needsTopic, Set<String> settings, List<String> types) {}

  /** Each Stream Deck model, in raptaboard's order. */
  static final Map<String, Deck> DECKS = new LinkedHashMap<>();

  private static final Map<String, Kind> KINDS = new LinkedHashMap<>();

  static {
    String text;
    try (var file = Catalog.class.getResourceAsStream("catalog.json")) {
      text = new String(file.readAllBytes(), StandardCharsets.UTF_8);
    } catch (IOException e) {
      throw new UncheckedIOException(e);
    }
    var catalog = Json.readObject(text);
    var deck = map(catalog.get("deck"));
    for (var each : list(deck.get("models"))) {
      var model = map(each);
      DECKS.put(
          (String) model.get("model"),
          new Deck(((Number) model.get("columns")).intValue(), ((Number) model.get("rows")).intValue()));
    }
    var common = new HashSet<>(strings(catalog.get("common_settings")));
    common.addAll(strings(deck.get("settings")));
    for (var each : list(catalog.get("widgets"))) {
      var widget = map(each);
      var settings = new HashSet<>(common);
      settings.addAll(strings(widget.get("settings")));
      var kind =
          new Kind(
              (Boolean) widget.get("needs_topic"), settings, strings(widget.get("topic_types")));
      KINDS.put((String) widget.get("name"), kind);
      strings(widget.get("also")).forEach(name -> KINDS.put(name, kind));
    }
  }

  private Catalog() {}

  @SuppressWarnings("unchecked")
  private static Map<String, Object> map(Object value) {
    return (Map<String, Object>) value;
  }

  private static List<?> list(Object value) {
    return (List<?>) value;
  }

  private static List<String> strings(Object value) {
    return list(value).stream().map(String.class::cast).toList();
  }

  /** Whether a widget comes from a raptaboard plugin, which the catalog can't check. */
  static boolean isPlugin(String kind) {
    return kind.startsWith("plugin:");
  }

  /** Checks that raptaboard has this widget. */
  static void checkKind(String kind) {
    if (!isPlugin(kind) && !KINDS.containsKey(kind)) {
      throw new PageException(
          "raptaboard has no widget \"" + kind + "\"." + hint(kind, KINDS.keySet()));
    }
  }

  /** Whether this widget shows a topic (a Label doesn't). */
  static boolean needsTopic(String kind) {
    return isPlugin(kind) || KINDS.get(kind).needsTopic();
  }

  /** Checks that the widget has this setting. */
  static void checkSetting(String kind, String name) {
    if (!isPlugin(kind) && !KINDS.get(kind).settings().contains(name)) {
      throw new PageException(
          kind + " has no setting \"" + name + "\"." + hint(name, KINDS.get(kind).settings()));
    }
  }

  /** Checks that the widget can show this type of topic. */
  static void checkDataType(String kind, String type) {
    if (isPlugin(kind)) {
      return;
    }
    var types = KINDS.get(kind).types();
    var anyStruct = type.endsWith("[]") ? "struct:*[]" : "struct:*";
    if (!types.contains(type) && !(type.startsWith("struct:") && types.contains(anyStruct))) {
      throw new PageException(
          kind
              + " can't show a "
              + type
              + " topic, only: "
              + (types.isEmpty() ? "a table" : String.join(", ", types))
              + ".");
    }
  }

  /** The name that was probably meant, as a sentence, or nothing. */
  static String hint(String name, Collection<String> names) {
    var distances = new HashMap<String, Integer>();
    names.forEach(each -> distances.put(each, distance(name, each)));
    return names.stream()
        .filter(each -> distances.get(each) * 5 <= 2 * Math.max(name.length(), each.length()))
        .min((a, b) -> distances.get(a).equals(distances.get(b)) ? a.compareTo(b) : distances.get(a) - distances.get(b))
        .map(close -> " Did you mean \"" + close + "\"?")
        .orElse("");
  }

  /** How many letters have to be added, removed, changed or swapped with the next to make one of the other. */
  private static int distance(String a, String b) {
    var table = new int[a.length() + 1][b.length() + 1];
    for (int i = 0; i <= a.length(); i++) {
      for (int j = 0; j <= b.length(); j++) {
        if (i == 0 || j == 0) {
          table[i][j] = i + j;
          continue;
        }
        int changed = table[i - 1][j - 1] + (a.charAt(i - 1) == b.charAt(j - 1) ? 0 : 1);
        table[i][j] = Math.min(changed, 1 + Math.min(table[i - 1][j], table[i][j - 1]));
        if (i > 1 && j > 1 && a.charAt(i - 1) == b.charAt(j - 2) && a.charAt(i - 2) == b.charAt(j - 1)) {
          table[i][j] = Math.min(table[i][j], table[i - 2][j - 2] + 1);
        }
      }
    }
    return table[a.length()][b.length()];
  }
}
