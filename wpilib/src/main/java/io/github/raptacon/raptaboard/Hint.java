package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.function.BooleanSupplier;

/** What one of the robot's own buttons, sticks or triggers does, shown above a page. Made with {@link Page#hint}. */
public final class Hint {
  /** What a person does with the button. Match how your code binds it. */
  public enum How {
    /** Tap it once and something happens once, such as "Next test" ({@code onTrue}). */
    PRESS,
    /** It runs only while it's down, and stops when let go ({@code whileTrue}). */
    HOLD,
    /** Tap it to start, and tap it again to stop ({@code toggleOnTrue}). */
    TOGGLE,
    /** Push a stick. */
    MOVE
  }

  /** Reads whether it's in use now. */
  final BooleanSupplier m_inUse;

  private final String m_title;
  private final Controls.Place m_place;
  private final int m_port;
  private String m_how;
  private String m_name = "";
  private String m_label;

  Hint(String title, Controls.Place place, int port, BooleanSupplier inUse) {
    if (title.isBlank()) {
      throw new PageException("A hint needs a title.");
    }
    m_title = title.strip();
    m_place = place;
    m_port = port;
    m_inUse = inUse;
    m_how = place.usual();
    m_label = place.label();
  }

  /**
   * Says what the person does with it. Left out, it's {@code PRESS} for a button, {@code HOLD} for a trigger and {@code
   * MOVE} for a stick.
   *
   * @param how what to do
   * @return this
   */
  public Hint how(How how) {
    m_how = how.name().toLowerCase(Locale.ROOT);
    return this;
  }

  /**
   * Says what people call the controller, such as {@code "driver"}. Left out, it's called by its number.
   *
   * @param name the name
   * @return this
   */
  public Hint name(String name) {
    m_name = name.strip();
    return this;
  }

  /**
   * Says what's printed on the button, such as {@code "Cross"}. Left out, the Xbox name.
   *
   * @param label the text
   * @return this
   */
  public Hint label(String label) {
    m_label = label.strip();
    return this;
  }

  Map<String, Object> toMap() {
    var controller = new LinkedHashMap<String, Object>();
    controller.put("button", m_place.place());
    controller.put("label", m_label);
    if (!m_name.isEmpty()) {
      controller.put("name", m_name);
    }
    controller.put("port", m_port);
    var hint = new LinkedHashMap<String, Object>();
    hint.put("title", m_title);
    hint.put("hint", true);
    hint.put("control", m_how);
    hint.put("controller", controller);
    return hint;
  }
}
