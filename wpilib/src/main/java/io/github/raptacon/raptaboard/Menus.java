package io.github.raptacon.raptaboard;

import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.StringPublisher;

/** Every menu, checkbox and label at the top of raptaboard's window now. */
final class Menus {
  /** How many the robot can have in each row at once. More would push the tabs down. */
  private static final Map<Integer, Integer> MOST = Map.of(1, 2, 2, 2, 3, 6);

  private static final int LONGEST_TITLE = 24;
  private static final int LONGEST_HINT = 200;

  private record Shown(int row, String text, StringPublisher topic) {}

  private final NetworkTableInstance m_nt;
  private final Map<String, Shown> m_shown = new HashMap<>();

  /** Each item's place, by id: the order they were first added in. One that comes back gets its old place. */
  private final Map<String, Integer> m_order = new HashMap<>();

  Menus(NetworkTableInstance nt) {
    m_nt = nt;
  }

  private static String id(String title) {
    var id = title.toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]+", "-").replaceAll("^-|-$", "");
    if (id.isEmpty() || title.length() > LONGEST_TITLE) {
      throw new PageException(
          "Menu title \"" + title + "\" must have a letter or number and at most " + LONGEST_TITLE + " characters.");
    }
    return id;
  }

  void add(String title, MenuItem item) {
    var id = id(title);
    if (item.m_hint.length() > LONGEST_HINT) {
      throw new PageException(
          title + ": the hint can have at most " + LONGEST_HINT + " characters.");
    }
    int row = item.m_row;
    if (!MOST.containsKey(row)) {
      throw new PageException(title + ": there is no row " + row + ", only 1, 2 and 3.");
    }
    long others =
        m_shown.entrySet().stream()
            .filter(each -> !each.getKey().equals(id) && each.getValue().row() == row)
            .count();
    if (others >= MOST.get(row)) {
      throw new PageException(
          title + ": row " + row + " is full, with " + MOST.get(row) + ". Remove one, or put it on a page.");
    }

    m_order.putIfAbsent(id, m_order.size());
    var details = new LinkedHashMap<String, Object>();
    details.put("id", id);
    details.put("title", title);
    details.put("kind", item.m_kind);
    details.put("topic", item.m_topic);
    details.put("row", row);
    details.put("order", m_order.get(id));
    if (!item.m_hint.isEmpty()) {
      details.put("hint", item.m_hint);
    }
    if (item.m_warn) {
      details.put("warn", true);
    }
    var text = Json.write(details);

    var shown = m_shown.get(id);
    if (shown != null && shown.text().equals(text)) {
      return;
    }
    var topic =
        shown != null ? shown.topic() : m_nt.getStringTopic("/raptaboard/Menus/" + id).publishEx("json", "{}");
    topic.set(text);
    m_shown.put(id, new Shown(row, text, topic));
  }

  void remove(String title) {
    var shown = m_shown.remove(id(title));
    if (shown != null) {
      shown.topic().close();
    }
  }
}
