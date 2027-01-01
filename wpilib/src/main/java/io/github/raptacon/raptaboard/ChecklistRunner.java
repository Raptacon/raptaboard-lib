package io.github.raptacon.raptaboard;

import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import org.wpilib.driverstation.DriverStationErrors;
import org.wpilib.networktables.BooleanPublisher;
import org.wpilib.networktables.DoublePublisher;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;
import org.wpilib.networktables.StringSubscriber;

/**
 * Puts checklists on the dashboard, and does the robot's part of the one that's running. raptaboard's
 * docs/checklists.md describes the topics.
 *
 * <p>raptaboard keeps the lists and the run, so a checklist goes on while the robot is off. The robot does what only it
 * can: it looks at the sensors of the step that's open, and runs its motors.
 */
final class ChecklistRunner {
  /** Where what a check reads is published, under its list's id and its step's. */
  static final String READINGS = "/raptaboard/Checklists/Readings";

  private static final String NO_SUCH_STEP =
      "The robot's code doesn't have this step any more. Skip it, or end the checklist and start it again";

  private final NetworkTableInstance m_nt;
  private final String m_code;
  private final Failures m_failures;
  private final Consumer<Page> m_addPage;
  private final StepMotors m_motors;
  private final Map<String, Checklist> m_lists = new HashMap<>();
  private final Map<String, StringPublisher> m_published = new HashMap<>();
  private final Map<String, String> m_sent = new HashMap<>();
  private final Map<String, DoublePublisher> m_numbers = new HashMap<>();
  private final Map<String, BooleanPublisher> m_lights = new HashMap<>();
  private final StringSubscriber m_runTopic;
  private final StringPublisher m_offer;

  private Map<String, Object> m_run = Map.of();
  private String m_runText = "";

  /** The run's id and turn for the step that's open, or null if none is. */
  private List<Object> m_opened;

  /** The step that's open, or null if none is or the robot doesn't have it. */
  private OpenStep m_open;

  ChecklistRunner(NetworkTableInstance nt, String code, Failures failures, Consumer<Page> addPage, Runnable giveWay) {
    m_nt = nt;
    m_code = code;
    m_failures = failures;
    m_addPage = addPage;
    m_motors = new StepMotors(failures, giveWay);
    m_runTopic = nt.getStringTopic("/raptaboard/Checklists/Run").subscribeEx("json", "");
    m_offer = nt.getStringTopic("/raptaboard/Checklists/Offer").publish();
    m_offer.set("");
  }

  void add(Checklist checklist) {
    checklist.check();
    var lists = checklist.allLists();
    var texts = new LinkedHashMap<String, String>();
    for (var list : lists) {
      if (m_lists.getOrDefault(list.m_id, list) != list) {
        throw new ChecklistException(
            "There is already another checklist with the id \"" + list.m_id + "\".");
      }
      var shown = list.toMap();
      if (!m_code.isEmpty()) {
        shown.put("code", m_code);
      }
      texts.put(list.m_id, Json.write(shown));
    }
    for (var list : lists) {
      for (var step : list.m_steps) {
        if (step instanceof Step.Run run) {
          run.own(list);
        }
      }
    }
    checklist.pages().forEach(m_addPage);
    lists.forEach(list -> m_lists.put(list.m_id, list));
    texts.forEach((id, text) -> publish("Lists/" + id, text));
  }

  void offer(Checklist checklist) {
    if (m_lists.get(checklist.m_id) != checklist) {
      throw new ChecklistException(
          "Add the checklist \"" + checklist.m_title + "\" before offering it.");
    }
    if (!isGoing()) {
      m_offer.set(checklist.m_id);
    }
  }

  /** The run as raptaboard last sent it, or empty. */
  Map<String, Object> run() {
    return Collections.unmodifiableMap(m_run);
  }

  void update(double now) {
    readRun(now);
    if (m_open != null) {
      var step = m_open.m_step;
      var hands = step instanceof Step.Run run ? m_motors.look(run) : null;
      m_open.update(now, Boolean.TRUE.equals(m_run.get("answered")), hands);
      showReading(step);
      var about = "step " + step.m_id;
      if (!m_open.m_error.isEmpty()) {
        m_failures.tell(about, "Step \"" + step.m_title + "\" failed: " + m_open.m_error);
      } else if (m_open.isDone()) {
        m_failures.clear(about);
      }
    }
    // Until the step is closed, also while the operator answers: normal buttons stay off its subsystems.
    m_motors.follow(m_open != null && m_open.m_step instanceof Step.Run run ? run : null, m_open != null && m_open.isMoving());
    showStep();
  }

  /** Stops the motors. */
  void release() {
    m_motors.release();
  }

  private boolean isGoing() {
    return !m_run.isEmpty() && !m_run.containsKey("result");
  }

  /** Takes in what raptaboard says about the run, and opens or closes a step. */
  private void readRun(double now) {
    // Once raptaboard has gone, so has its topic: nothing is open then.
    var text = m_runTopic.getTopic().exists() ? m_runTopic.get() : "";
    if (!text.equals(m_runText)) {
      m_runText = text;
      var run = text.isEmpty() ? Map.<String, Object>of() : Json.readObject(text);
      if (run == null) {
        DriverStationErrors.reportWarning("raptaboard: a checklist's run that isn't one", false);
        run = Map.of();
      }
      m_run = run;
      if (isGoing()) {
        m_offer.set("");
      }
    }
    if (!Boolean.TRUE.equals(m_run.get("open"))) {
      m_opened = null;
      m_open = null;
      return;
    }
    var opened = Arrays.asList(m_run.get("id"), m_run.get("turn"));
    if (!opened.equals(m_opened)) {
      m_opened = opened;
      var step = find(innermost(), m_run.get("step"));
      m_open = step == null ? null : new OpenStep(step, now, m_failures);
    }
  }

  /** The id of the list the run is in now. */
  private String innermost() {
    return m_run.get("path") instanceof List<?> path && !path.isEmpty()
        ? String.valueOf(path.getLast())
        : "";
  }

  /** A list's step, if it has something for the robot to do. */
  private Step.Decided<?> find(String list, Object id) {
    if (m_lists.containsKey(list)) {
      for (var step : m_lists.get(list).m_steps) {
        if (step.m_id.equals(id) && step instanceof Step.Decided<?> decided) {
          return decided;
        }
      }
    }
    return null;
  }

  private void showStep() {
    var shown = new LinkedHashMap<String, Object>();
    if (m_opened != null) {
      shown.put("run", m_opened.get(0));
      shown.put("turn", m_opened.get(1));
      if (m_open == null) {
        shown.put("phase", "blocked");
        shown.put("message", NO_SUCH_STEP);
      } else {
        shown.putAll(m_open.says());
      }
    }
    publish("Step", Json.write(shown));
  }

  /** What the step's check reads now, for the widget on the step. */
  private void showReading(Step.Decided<?> step) {
    var reading = step.reading();
    if (reading == null) {
      return;
    }
    var name = READINGS + "/" + innermost() + "/" + step.m_id;
    try {
      if (reading.m_number != null) {
        double value = reading.m_number.getAsDouble();
        m_numbers.computeIfAbsent(name, n -> m_nt.getDoubleTopic(n).publish()).set(value);
      } else {
        boolean value = reading.m_light.getAsBoolean();
        m_lights.computeIfAbsent(name, n -> m_nt.getBooleanTopic(n).publish()).set(value);
      }
    } catch (Exception e) {
      // The check fails its step with the reason.
    }
  }

  private void publish(String name, String text) {
    if (!text.equals(m_sent.put(name, text))) {
      m_published
          .computeIfAbsent(
              name,
              n ->
                  m_nt.getStringTopic("/raptaboard/Checklists/" + n)
                      .publishEx("json", "{}", PubSubOption.SEND_ALL))
          .set(text);
    }
  }
}
