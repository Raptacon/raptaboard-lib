package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import java.util.Map;

/** One of a page's buttons that run motors. Made with {@link Page#control}. */
public final class Control {
  final String m_title;
  final Motion m_motion;
  final ControllerButton m_button;
  final double m_limit;
  private final Page m_page;
  private boolean m_toggle;

  Control(Page page, String title, Motion motion, ControllerButton button, double limit) {
    m_page = page;
    m_title = title;
    m_motion = motion;
    m_button = button;
    m_limit = limit;
  }

  /**
   * One press turns the motors on and the next off, for when a person can't hold the button. Disabling the robot or
   * leaving the page turns them off as well.
   *
   * @return this
   * @throws PageException if the page is added already
   */
  public Control toggle() {
    m_page.checkNotAdded();
    m_toggle = true;
    return this;
  }

  boolean isToggle() {
    return m_toggle;
  }

  Map<String, Object> toMap() {
    var shown = new LinkedHashMap<String, Object>();
    shown.put("title", m_title);
    shown.put("control", m_toggle ? "toggle" : "hold");
    shown.put("controller", m_button.toMap());
    shown.put("limit_s", m_limit);
    return shown;
  }
}
