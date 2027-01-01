package io.github.raptacon.raptaboard;

import static org.wpilib.units.Units.Seconds;

import java.util.ArrayDeque;
import java.util.function.BooleanSupplier;
import java.util.function.DoubleSupplier;
import java.util.function.Supplier;
import org.wpilib.units.measure.Time;

/**
 * Checks: how the robot decides that a step worked. Import them with {@code import static
 * io.github.raptacon.raptaboard.Checks.*;}.
 *
 * <p>Each takes a function that reads the sensor, not its value now, so it can look again every loop. Each but {@link
 * #seen} also brings a widget to its step, showing what the robot reads now.
 */
public final class Checks {
  private Checks() {}

  /**
   * Passes once a position has changed enough, either way, since the step began.
   *
   * @param position reads the position
   * @param atLeast how far it must move, in the position's own units
   * @return the check
   */
  public static Moved moved(DoubleSupplier position, double atLeast) {
    return new Moved(position, atLeast);
  }

  /**
   * Passes once a reading has stayed close to a target, for half a second unless {@link Within#forTime(double)} says
   * otherwise.
   *
   * @param value reads the value
   * @param target what it should be
   * @param tolerance how far off it may be, either way
   * @return the check
   */
  public static Within within(DoubleSupplier value, double target, double tolerance) {
    return new Within(value, target, tolerance);
  }

  /**
   * Passes the first time a function is true: for anything the other checks don't cover.
   *
   * @param condition what to wait for
   * @return the check
   */
  public static Seen seen(BooleanSupplier condition) {
    return new Seen(condition);
  }

  /**
   * Passes when a beam break sensor sees a hand come and go. It has to read clear first, then broken, then clear. The
   * step's question is asked while the beam is still blocked, so one person holds their hand there and the other
   * answers.
   *
   * @param broken reads the sensor: true while the beam is blocked
   * @return the check
   */
  public static OnThenOff beamBreak(BooleanSupplier broken) {
    return new OnThenOff(
        broken,
        "Beam",
        "broken",
        "clear",
        "Block the beam",
        "Keep the beam blocked",
        "Now take your hand out");
  }

  /**
   * Passes when a limit switch is pressed and let go. It works like {@link #beamBreak}.
   *
   * @param isPressed reads the switch: true while it's pressed
   * @return the check
   */
  public static OnThenOff pressed(BooleanSupplier isPressed) {
    return new OnThenOff(
        isPressed,
        "Switch",
        "pressed",
        "released",
        "Press the switch",
        "Keep the switch pressed",
        "Now let go of the switch");
  }

  /** A position that has to change. Made with {@link Checks#moved}. */
  public static final class Moved implements Check {
    private final DoubleSupplier m_position;
    private final double m_atLeast;
    private String m_unit = "";

    /** Where the newest try began. */
    private double m_start = Double.NaN;

    private Moved(DoubleSupplier position, double atLeast) {
      m_position = position;
      m_atLeast = atLeast;
    }

    /**
     * Names the units, for the message and the log.
     *
     * @param unit the units' name, such as {@code "turns"}
     * @return this
     */
    public Moved unit(String unit) {
      m_unit = unit;
      return this;
    }

    @Override
    public Try begin() {
      m_start = m_position.getAsDouble();
      return look -> {
        double distance = Math.abs(m_position.getAsDouble() - m_start);
        var measured = "moved " + Texts.amount(distance, m_unit);
        // A reading that isn't a number (NaN) never passes.
        if (distance >= m_atLeast) {
          return Progress.pass(measured);
        }
        var needed = Texts.amount(m_atLeast, m_unit);
        return look.last()
            ? Progress.fail(measured, "It has to move " + needed)
            : Progress.waiting("Move it at least " + needed);
      };
    }

    @Override
    public Reading reading() {
      // From where the step began, so it shows how much is left to go.
      return Reading.number(
          "Moved",
          () -> Double.isNaN(m_start) ? 0 : Math.abs(m_position.getAsDouble() - m_start),
          m_unit);
    }
  }

  /** A reading that has to stay close to a target. Made with {@link Checks#within}. */
  public static final class Within implements Check {
    private final DoubleSupplier m_value;
    private final double m_target;
    private final double m_tolerance;
    private double m_for = 0.5;
    private String m_unit = "";

    private Within(DoubleSupplier value, double target, double tolerance) {
      m_value = value;
      m_target = target;
      m_tolerance = tolerance;
    }

    /**
     * Names the units, for the message and the log.
     *
     * @param unit the units' name, such as {@code "rpm"}
     * @return this
     */
    public Within unit(String unit) {
      m_unit = unit;
      return this;
    }

    /**
     * Sets how long it has to stay there.
     *
     * @param seconds the time, seconds
     * @return this
     */
    public Within forTime(double seconds) {
      m_for = seconds;
      return this;
    }

    /**
     * Sets how long it has to stay there.
     *
     * @param time the time
     * @return this
     */
    public Within forTime(Time time) {
      return forTime(time.in(Seconds));
    }

    @Override
    public Try begin() {
      return new Try() {
        private double m_since = Double.NaN;

        @Override
        public Progress look(Look look) {
          double reading = m_value.getAsDouble();
          if (!(Math.abs(reading - m_target) <= m_tolerance)) {
            m_since = Double.NaN;
          } else if (Double.isNaN(m_since)) {
            m_since = look.now();
          }
          double held = look.now() - m_since;
          var measured = Texts.amount(reading, m_unit);
          if (held >= m_for) {
            return Progress.pass(measured + " for " + Texts.seconds(held) + " s");
          }
          return look.last()
              ? Progress.fail(
                  measured,
                  "It has to stay within " + Texts.number(m_tolerance) + " of " + Texts.number(m_target))
              : Progress.waiting("Waiting for " + Texts.amount(m_target, m_unit));
        }
      };
    }

    @Override
    public Reading reading() {
      return Reading.number("Now", m_value, m_unit);
    }
  }

  /** Anything that becomes true. Made with {@link Checks#seen}. */
  public static final class Seen implements Check {
    private final BooleanSupplier m_condition;
    private String m_message = "";
    private Supplier<String> m_measured = () -> "";

    private Seen(BooleanSupplier condition) {
      m_condition = condition;
    }

    /**
     * Says what the operator should do meanwhile. Left out, the step's title says it.
     *
     * @param message what to do
     * @return this
     */
    public Seen message(String message) {
      m_message = message;
      return this;
    }

    /**
     * Makes the text for the log, once it's true.
     *
     * @param measured makes the text
     * @return this
     */
    public Seen measured(Supplier<String> measured) {
      m_measured = measured;
      return this;
    }

    @Override
    public Try begin() {
      return look ->
          m_condition.getAsBoolean()
              ? Progress.pass(m_measured.get())
              : Progress.waiting(m_message);
    }
  }

  /** A sensor that has to go on and off again. Made with {@link Checks#beamBreak} or {@link Checks#pressed}. */
  public static final class OnThenOff implements Check {
    /** This many changes within a second is a flickering signal, not a hand. */
    private static final int FLICKER_CHANGES = 6;

    /** How long it must stay off again before the check ends, seconds. A loose wire doesn't. */
    private static final double STEADY = 0.5;

    private final BooleanSupplier m_read;
    private final String m_title;
    private final String m_on;
    private final String m_off;
    private final String m_do;
    private final String m_keep;
    private final String m_undo;
    private boolean m_sticky;

    private OnThenOff(
        BooleanSupplier read, String title, String on, String off, String todo, String keep, String undo) {
      m_read = read;
      m_title = title;
      m_on = on;
      m_off = off;
      m_do = todo;
      m_keep = keep;
      m_undo = undo;
    }

    /**
     * For one person alone: the step's question comes after the sensor is off again, with what was seen.
     *
     * @return this
     */
    public OnThenOff sticky() {
      m_sticky = true;
      return this;
    }

    @Override
    public Reading reading() {
      return Reading.light(m_title, m_read, m_on, m_off);
    }

    @Override
    public Try begin() {
      return new Watching();
    }

    private enum Part {
      START,
      TURN_ON,
      ANSWER,
      TURN_OFF,
      SEEN
    }

    private final class Watching implements Try {
      private final ArrayDeque<Double> m_changes = new ArrayDeque<>();
      private Part m_part = Part.START;
      private boolean m_isOn;
      private double m_since;
      private double m_began;
      private String m_measured = "";

      /** Reads it. Returns whether it's flickering. */
      private boolean flickers(double now) {
        boolean on = m_read.getAsBoolean();
        if (on != m_isOn) {
          m_isOn = on;
          m_since = now;
          m_changes.addLast(now);
          if (m_changes.size() > FLICKER_CHANGES) {
            m_changes.removeFirst();
          }
        }
        return m_changes.size() == FLICKER_CHANGES && m_changes.getLast() - m_changes.getFirst() <= 1.0;
      }

      @Override
      public Progress look(Look look) {
        if (m_part == Part.START) {
          m_isOn = m_read.getAsBoolean();
          m_since = look.now();
          if (m_isOn) {
            // Stuck on, which a cut wire can look like.
            return Progress.fail(
                m_on + " from the start", "It read " + m_on + " before anyone touched it");
          }
          m_part = Part.TURN_ON;
        } else if (m_part != Part.SEEN && flickers(look.now())) {
          return Progress.fail(
              FLICKER_CHANGES + " changes in a second", "The signal flickers: check the wiring");
        }

        // One part can end and the next begin in the same look.
        if (m_part == Part.TURN_ON) {
          if (!m_isOn) {
            return look.last()
                ? Progress.fail("stayed " + m_off, "It never read " + m_on)
                : Progress.waiting(m_do);
          }
          m_part = Part.ANSWER;
        }
        if (m_part == Part.ANSWER) {
          // Asked with it still on, unless it's sticky.
          if (!m_sticky && !look.answered()) {
            return m_isOn ? Progress.ask(m_keep) : Progress.waiting(m_do);
          }
          m_began = m_since;
          m_part = Part.TURN_OFF;
        }
        if (m_part == Part.TURN_OFF) {
          boolean steady = !m_isOn && look.now() - m_since >= STEADY;
          // Off when the time is up is off in time.
          if (!steady && !(look.last() && !m_isOn)) {
            return look.last()
                ? Progress.fail("stayed " + m_on, "It never went back to " + m_off)
                : Progress.waiting(m_undo);
          }
          m_measured =
              m_on + " for " + Texts.seconds(Math.max(m_since - m_began, 0)) + " s, then " + m_off;
          m_part = Part.SEEN;
        }
        return look.answered() ? Progress.pass(m_measured) : Progress.ask("Seen: " + m_measured);
      }
    }
  }
}
