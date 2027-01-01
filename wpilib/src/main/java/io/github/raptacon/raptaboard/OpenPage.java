package io.github.raptacon.raptaboard;

import java.util.Map;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.networktables.StringSubscriber;

/**
 * The page raptaboard shows now: runs its controls, and says which of its hints are in use.
 *
 * <p>raptaboard says which page is open on {@code /raptaboard/OpenPage}, and the robot answers on {@code
 * /raptaboard/PageControls}.
 */
final class OpenPage {
  private final Map<String, Page> m_pages;
  private final PageMotors m_motors;
  private final StringSubscriber m_open;
  private final StringPublisher m_state;
  private String m_sent = "";

  OpenPage(NetworkTableInstance nt, Map<String, Page> pages, Failures failures) {
    m_pages = pages;
    m_motors = new PageMotors(failures);
    m_open = nt.getStringTopic("/raptaboard/OpenPage").subscribe("");
    m_state = nt.getStringTopic("/raptaboard/PageControls").publishEx("json", "{}");
  }

  /** The page raptaboard shows, if it's one of these. Null if not. */
  Page page() {
    // Once raptaboard has gone, so has its topic.
    return m_open.getTopic().exists() ? m_pages.get(m_open.get()) : null;
  }

  /** A checklist's step needs its motors now. */
  void giveWay() {
    m_motors.giveWay();
  }

  /** Stops the motors. */
  void release() {
    m_motors.release();
  }

  void update(double now) {
    var page = page();
    var state = m_motors.look(page, now);
    if (page != null) {
      var pressed = page.hintsInUse();
      if (!pressed.isEmpty()) {
        state.put("page", page.m_id);
        state.put("pressed", pressed);
      }
    }
    var text = Json.write(state);
    if (!text.equals(m_sent)) {
      m_state.set(text);
      m_sent = text;
    }
  }
}
