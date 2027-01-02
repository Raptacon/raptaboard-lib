package io.github.raptacon.raptaboard;

import static org.wpilib.units.Units.Seconds;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.function.BooleanSupplier;
import java.util.function.DoubleSupplier;
import java.util.function.Function;
import java.util.function.Supplier;
import java.util.stream.Collectors;
import org.wpilib.hardware.bus.CANPort;
import org.wpilib.math.filter.Debouncer;
import org.wpilib.math.filter.Debouncer.DebounceType;
import org.wpilib.system.RobotController;
import org.wpilib.units.measure.Time;

/**
 * Checks: how the robot decides that a step worked, and the parts to build your own from. Import them with {@code import static
 * io.github.raptacon.raptaboard.Checks.*;}.
 *
 * <p>Each takes a function that reads the sensor, not its value now, so it can look again every loop. Each but {@link
 * #seen} and {@link #canWiring} also brings a widget to its step, showing what the robot reads now.
 *
 * <p>When one of those isn't enough, build on it. Nothing here is judged unless you ask:
 *
 * <ul>
 *   <li>{@link #debounced} is a filter: it cleans up a signal.
 *   <li>{@link #startFromCleared} has the operator clear the sensor before a check begins.
 *   <li>Guards say what must not happen meanwhile: {@link #noFlicker}, {@link #noChange}, {@link #noDropouts},
 *       {@link #noCanErrors}, {@link #noIncrease}.
 *   <li>{@link #checkWhile} is a check that also fails if a guard sees something. {@link #watchUntilDone} is only
 *       guards, until the operator says they're done.
 * </ul>
 */
public final class Checks {
  /** A bus's receive errors, transmit errors, and how often it shut itself off. */
  record CanCounts(int receive, int transmit, int off) {}

  /** Reads WPILib's counts. Tests put their own here. */
  static Function<CANPort, CanCounts> s_canCounts = Checks::canCounts;

  private Checks() {}

  static CanCounts canCounts(CANPort bus) {
    var status = RobotController.getCANStatus(bus);
    return new CanCounts(status.receiveErrorCount, status.transmitErrorCount, status.busOffCount);
  }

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
   * Passes once a sensor is triggered: a switch, a beam, a Hall effect sensor, or any other that's true or false.
   *
   * <p>It makes no difference which way round it reads, normally open or normally closed: what it reads when the step
   * opens is released, and the other is triggered. So it has to be released when the step opens; {@link
   * #startFromCleared} sees to that.
   *
   * @param signal reads the sensor
   * @return the check
   */
  public static Triggered triggered(BooleanSupplier signal) {
    return new Triggered(signal, 0);
  }

  /**
   * Passes once a sensor has been triggered for a while without a break. Like {@link #triggered}, it reads either way
   * round.
   *
   * @param signal reads the sensor
   * @param seconds how long, seconds
   * @return the check
   */
  public static Triggered triggeredFor(BooleanSupplier signal, double seconds) {
    return new Triggered(signal, seconds);
  }

  /**
   * Passes once a sensor has been triggered for a while without a break. Like {@link #triggered}, it reads either way
   * round.
   *
   * @param signal reads the sensor
   * @param time how long
   * @return the check
   */
  public static Triggered triggeredFor(BooleanSupplier signal, Time time) {
    return triggeredFor(signal, time.in(Seconds));
  }

  /**
   * Passes once a sensor is triggered and then released again. Like {@link #triggered}, it reads either way round.
   *
   * <p>The step's question is asked while it's still triggered, so one person keeps it there and the other answers. It
   * doesn't judge how steady the signal is: add {@link #noFlicker} for that.
   *
   * @param signal reads the sensor
   * @return the check
   */
  public static TriggeredAndReleased triggeredAndReleased(BooleanSupplier signal) {
    return new TriggeredAndReleased(signal);
  }

  /**
   * {@link #triggeredAndReleased} in the words of a beam break sensor: a hand comes and goes.
   *
   * @param signal reads the sensor, either way round; the beam has to be clear when the step opens
   * @return the check
   */
  public static TriggeredAndReleased beamBreak(BooleanSupplier signal) {
    return triggeredAndReleased(signal)
        .title("Beam")
        .words("broken", "clear")
        .trigger("Block the beam")
        .hold("Keep the beam blocked")
        .release("Now take your hand out");
  }

  /**
   * {@link #triggeredAndReleased} in the words of a switch that's pressed by hand.
   *
   * @param signal reads the switch, normally open or normally closed; nobody may press it when the step opens
   * @return the check
   */
  public static TriggeredAndReleased pressed(BooleanSupplier signal) {
    return triggeredAndReleased(signal)
        .title("Switch")
        .words("pressed", "released")
        .trigger("Press the switch")
        .hold("Keep the switch pressed")
        .release("Now let go of the switch");
  }

  /**
   * Passes once a position has been to both ends of its range, in either order. For an arm or elevator moved by hand.
   * The step says how far it got so far, so one that sticks shows, and so does a sensor that counts the wrong way.
   *
   * <p>An encoder that counts from where it was switched on has to be zeroed first; {@link #moved} doesn't need that.
   *
   * @param position reads the position, from any encoder
   * @param low the low end, a little inside the real one
   * @param high the high end
   * @return the check
   * @throws IllegalArgumentException if low isn't below high
   */
  public static ThroughRange throughRange(DoubleSupplier position, double low, double high) {
    return new ThroughRange(position, low, high);
  }

  /**
   * Fails on any new error on the CAN buses while someone moves the wires. They say when they're done. The same as
   * {@code watchUntilDone(noCanErrors(...))}. The step needs an {@code ask}.
   *
   * @param buses the buses, such as {@code CANPort.CAN_S0}
   * @return the check
   * @throws IllegalArgumentException without a bus
   */
  public static Check canWiring(CANPort... buses) {
    return watchUntilDone(noCanErrors(buses));
  }

  /**
   * Fails if a sensor changes while someone moves its wires, and nobody triggers it. They say when they're done. It
   * works on a switch that's closed meanwhile, as a broken wire opens it. An open one reads the same with a broken wire.
   *
   * <p>The same as {@code watchUntilDone(noChange(...))}, with a light. The step needs an {@code ask}.
   *
   * @param signal reads the sensor, either way round
   * @return the check
   */
  public static Check sensorWiring(BooleanSupplier signal) {
    var sensor = new Trigger(signal);
    var untilDone = watchUntilDone(noChange(signal, "The sensor"));
    return new Guarded(
        () -> {
          sensor.start();
          return untilDone.begin();
        },
        Reading.light("Sensor", sensor, "changed", "steady"),
        true);
  }

  /**
   * A signal that changes only once it has kept its new value for a while, both ways.
   *
   * @param signal reads the sensor
   * @param seconds how long, seconds
   * @return the signal, to give to a check
   */
  public static BooleanSupplier debounced(BooleanSupplier signal, double seconds) {
    var filter = new Debouncer(seconds, DebounceType.BOTH);
    return () -> filter.calculate(signal.getAsBoolean());
  }

  /**
   * A signal that changes only once it has kept its new value for a while, both ways.
   *
   * @param signal reads the sensor
   * @param time how long
   * @return the signal, to give to a check
   */
  public static BooleanSupplier debounced(BooleanSupplier signal, Time time) {
    return debounced(signal, time.in(Seconds));
  }

  /**
   * Has the operator clear the sensor before a check begins: "Clear the sensor first".
   *
   * @param check begins once it's cleared
   * @param cleared says whether it is: true when nothing triggers the sensor
   * @return the check
   */
  public static Check startFromCleared(Check check, BooleanSupplier cleared) {
    return startFromCleared(check, cleared, "Clear the sensor first");
  }

  /**
   * Has the operator clear the sensor, or whatever else is in the way, before a check begins. {@link #triggered} and
   * the like take what a sensor reads at first for released. This makes sure that it is.
   *
   * @param check begins once it's cleared
   * @param cleared says whether it is: true when nothing triggers the sensor
   * @param message tells the operator what to do until then
   * @return the check
   */
  public static Check startFromCleared(Check check, BooleanSupplier cleared, String message) {
    return new FromCleared(check, cleared, message);
  }

  /**
   * A check that also fails as soon as a guard sees something wrong.
   *
   * @param check decides when it worked, and brings its widget
   * @param guards what must not happen meanwhile
   * @return the check
   * @throws IllegalArgumentException without a guard
   */
  public static Check checkWhile(Check check, Guard... guards) {
    needGuards("checkWhile", guards);
    return new Guarded(
        () -> {
          var looks = begin(guards);
          var checking = check.begin();
          return look -> {
            var wrong =
                looks.stream()
                    .map(each -> each.look(look.now()))
                    .filter(text -> !text.isEmpty())
                    .collect(Collectors.joining("; "));
            return wrong.isEmpty() ? checking.look(look) : Progress.fail("", wrong);
          };
        },
        check.reading(),
        check.needsAsk());
  }

  /**
   * Only watches for trouble, until the operator answers the step's question. What a guard sees is shown at once, and
   * it goes on counting, so the operator can go back and find the spot. Any of it fails the step in the end, even if
   * all is well again. The step needs an {@code ask}.
   *
   * @param guards what must not happen
   * @return the check
   * @throws IllegalArgumentException without a guard
   */
  public static Check watchUntilDone(Guard... guards) {
    needGuards("watchUntilDone", guards);
    return new Guarded(() -> new UntilDone(begin(guards)), null, true);
  }

  private static void needGuards(String name, Guard... guards) {
    if (guards.length == 0) {
      throw new IllegalArgumentException(name + " needs a guard, such as noFlicker(...).");
    }
  }

  private static List<Guard.Try> begin(Guard... guards) {
    return Arrays.stream(guards).map(Guard::begin).toList();
  }

  /**
   * Nothing may change this often, as a loose wire does. Give it the sensor itself, not a filtered one.
   *
   * @param signal reads the sensor
   * @param changes this many changes, on and off counted separately, is too many
   * @param withinSeconds in this time, seconds
   * @return the guard
   * @throws IllegalArgumentException if changes is less than 2, or the time isn't more than 0
   */
  public static Guard noFlicker(BooleanSupplier signal, int changes, double withinSeconds) {
    var when = Texts.number(withinSeconds) + " s";
    if (changes < 2 || !(withinSeconds > 0)) {
      throw new IllegalArgumentException(
          "noFlicker needs 2 or more changes in more than 0 s, not " + changes + " in " + when + ".");
    }
    return () ->
        new Guard.Try() {
          private final ArrayDeque<Double> m_times = new ArrayDeque<>();
          private boolean m_was = signal.getAsBoolean();

          @Override
          public String look(double now) {
            if (signal.getAsBoolean() == m_was) {
              return "";
            }
            m_was = !m_was;
            m_times.addLast(now);
            if (m_times.size() > changes) {
              m_times.removeFirst();
            }
            // Not exactly, as times are sums of loops.
            return m_times.size() == changes && now - m_times.getFirst() <= withinSeconds + 1e-6
                ? "The signal flickers: " + changes + " changes in " + when
                : "";
          }
        };
  }

  /**
   * Nothing may change this often, as a loose wire does. Give it the sensor itself, not a filtered one.
   *
   * @param signal reads the sensor
   * @param changes this many changes, on and off counted separately, is too many
   * @param within in this time
   * @return the guard
   * @throws IllegalArgumentException if changes is less than 2, or the time isn't more than 0
   */
  public static Guard noFlicker(BooleanSupplier signal, int changes, Time within) {
    return noFlicker(signal, changes, within.in(Seconds));
  }

  /**
   * A signal may not change from what it read when the step opened, whichever that is. It counts how often it does, and
   * for how long.
   *
   * @param signal reads it
   * @return the guard
   */
  public static Guard noChange(BooleanSupplier signal) {
    return noChange(signal, "The signal");
  }

  /**
   * A signal may not change from what it read when the step opened, whichever that is. It counts how often it does, and
   * for how long.
   *
   * @param signal reads it
   * @param name what it's called in the message
   * @return the guard
   */
  public static Guard noChange(BooleanSupplier signal, String name) {
    return () -> {
      var sensor = new Trigger(signal);
      sensor.start();
      return new CountTimes(sensor, name + " changed");
    };
  }

  /**
   * A signal that should be true may not go false, such as whether a device answers. It counts how often it does, and
   * for how long. Unlike {@link #noChange}, it's also wrong if it's false when the step opens.
   *
   * @param signal reads it: true while all is well
   * @return the guard
   */
  public static Guard noDropouts(BooleanSupplier signal) {
    return noDropouts(signal, "The signal");
  }

  /**
   * A signal that should be true may not go false, such as whether a device answers. It counts how often it does, and
   * for how long. Unlike {@link #noChange}, it's also wrong if it's false when the step opens.
   *
   * @param signal reads it: true while all is well
   * @param name what it's called in the message
   * @return the guard
   */
  public static Guard noDropouts(BooleanSupplier signal, String name) {
    return () -> new CountTimes(() -> !signal.getAsBoolean(), name + " dropped out");
  }

  /**
   * A count of yours may not go up, such as the errors of a CANivore. What it was when the step opened is fine.
   *
   * @param name what it counts, for the message
   * @param count reads it
   * @return the guard
   */
  public static Guard noIncrease(String name, DoubleSupplier count) {
    return () -> {
      var rise = new Rise(count.getAsDouble());
      return now -> {
        double total = rise.add(count.getAsDouble());
        return total > 0 ? name + ": up " + Texts.number(total) : "";
      };
    };
  }

  /**
   * No CAN bus may have a new error: one in receiving or sending, or shutting itself off. It goes by WPILib's counts
   * for each bus, so it can't say which device or wire it was. Errors from before the step opened don't count.
   *
   * @param buses the buses, such as {@code CANPort.CAN_S0}
   * @return the guard
   * @throws IllegalArgumentException without a bus
   */
  public static Guard noCanErrors(CANPort... buses) {
    if (buses.length == 0) {
      throw new IllegalArgumentException("noCanErrors needs a bus, such as CANPort.CAN_S0.");
    }
    return () -> {
      var rises = Arrays.stream(buses).map(BusRise::new).toList();
      return now ->
          rises.stream().map(BusRise::look).filter(text -> !text.isEmpty()).collect(Collectors.joining("; "));
    };
  }

  /** A yes or no sensor that's triggered when it reads something else than when the step opened. */
  private static final class Trigger implements BooleanSupplier {
    private final BooleanSupplier m_signal;
    private boolean m_started;
    private boolean m_atFirst;

    Trigger(BooleanSupplier signal) {
      m_signal = signal;
    }

    void start() {
      m_atFirst = m_signal.getAsBoolean();
      m_started = true;
    }

    @Override
    public boolean getAsBoolean() {
      return m_started && m_signal.getAsBoolean() != m_atFirst;
    }
  }

  /** Counts how often something is wrong, and for how long at most. */
  private static final class CountTimes implements Guard.Try {
    private final BooleanSupplier m_isWrong;
    private final String m_text;
    private int m_count;
    private double m_longest;
    private double m_since = Double.NaN;

    CountTimes(BooleanSupplier isWrong, String text) {
      m_isWrong = isWrong;
      m_text = text;
    }

    @Override
    public String look(double now) {
      if (!Double.isNaN(m_since)) {
        m_longest = Math.max(m_longest, now - m_since);
      }
      if (!m_isWrong.getAsBoolean()) {
        m_since = Double.NaN;
      } else if (Double.isNaN(m_since)) {
        m_count++;
        m_since = now;
      }
      return m_count == 0 ? "" : m_text + " " + m_count + "×, longest " + Texts.amount(m_longest, "s");
    }
  }

  /** How much a count went up in all. Going down doesn't take anything off. */
  private static final class Rise {
    private double m_last;
    private double m_total;

    Rise(double first) {
      m_last = first;
    }

    double add(double count) {
      if (count > m_last) {
        m_total += count - m_last;
      }
      if (!Double.isNaN(count)) {
        m_last = count;
      }
      return m_total;
    }
  }

  /** What went wrong on one bus. */
  private static final class BusRise {
    private final CANPort m_bus;
    private final Rise m_receive;
    private final Rise m_transmit;
    private final Rise m_off;

    BusRise(CANPort bus) {
      m_bus = bus;
      var first = s_canCounts.apply(bus);
      m_receive = new Rise(first.receive);
      m_transmit = new Rise(first.transmit);
      m_off = new Rise(first.off);
    }

    String look() {
      var counts = s_canCounts.apply(m_bus);
      double errors = m_receive.add(counts.receive) + m_transmit.add(counts.transmit);
      double off = m_off.add(counts.off);
      var parts = new ArrayList<String>();
      if (errors > 0) {
        parts.add("error count up " + Texts.number(errors));
      }
      if (off > 0) {
        parts.add("shut itself off " + Texts.number(off) + "×");
      }
      return parts.isEmpty() ? "" : m_bus.name() + ": " + String.join(", ", parts);
    }
  }

  /** A check that begins once something is cleared. */
  private static final class FromCleared implements Check {
    private final Check m_check;
    private final BooleanSupplier m_cleared;
    private final String m_message;

    /** The newest try of the check, once it has begun. */
    private Try m_checking;

    FromCleared(Check check, BooleanSupplier cleared, String message) {
      m_check = check;
      m_cleared = cleared;
      m_message = message;
    }

    @Override
    public boolean needsAsk() {
      return m_check.needsAsk();
    }

    @Override
    public Reading reading() {
      var reading = m_check.reading();
      if (reading == null || reading.m_light == null) {
        return reading;
      }
      // Until it begins, the check can't know what triggered is.
      return Reading.light(
          reading.m_title,
          () -> m_checking == null ? !m_cleared.getAsBoolean() : reading.m_light.getAsBoolean(),
          reading.m_on,
          reading.m_off);
    }

    @Override
    public Try begin() {
      m_checking = null;
      return look -> {
        if (m_checking == null) {
          if (!m_cleared.getAsBoolean()) {
            return look.last() ? Progress.fail("", "It was never cleared") : Progress.waiting(m_message);
          }
          m_checking = m_check.begin();
        }
        return m_checking.look(look);
      };
    }
  }

  /** A check made of others. */
  private record Guarded(Supplier<Try> start, Reading reading, boolean needsAsk) implements Check {
    @Override
    public Try begin() {
      return start.get();
    }
  }

  /** One try of {@link #watchUntilDone}. */
  private static final class UntilDone implements Check.Try {
    private final List<Guard.Try> m_looks;
    private final String[] m_wrong;
    private double m_began = Double.NaN;

    UntilDone(List<Guard.Try> looks) {
      m_looks = looks;
      m_wrong = new String[looks.size()];
      Arrays.fill(m_wrong, "");
    }

    @Override
    public Progress look(Look look) {
      if (Double.isNaN(m_began)) {
        m_began = look.now();
      }
      for (int i = 0; i < m_wrong.length; i++) {
        // What one saw stays, even if it has nothing to say now.
        var text = m_looks.get(i).look(look.now());
        m_wrong[i] = text.isEmpty() ? m_wrong[i] : text;
      }
      var wrong = Arrays.stream(m_wrong).filter(text -> !text.isEmpty()).collect(Collectors.joining("; "));
      if (!look.answered()) {
        return Progress.ask(wrong.isEmpty() ? "No problems so far" : wrong);
      }
      return wrong.isEmpty()
          ? Progress.pass("no problems in " + Texts.seconds(look.now() - m_began) + " s")
          : Progress.fail("", wrong);
    }
  }

  /** A position that has to go through its range. Made with {@link Checks#throughRange}. */
  public static final class ThroughRange implements Check {
    private final DoubleSupplier m_position;
    private final double m_low;
    private final double m_high;
    private String m_unit = "";

    private ThroughRange(DoubleSupplier position, double low, double high) {
      if (!(low < high)) {
        throw new IllegalArgumentException(
            "throughRange goes from low to high, not from "
                + Texts.number(low)
                + " to "
                + Texts.number(high)
                + ".");
      }
      m_position = position;
      m_low = low;
      m_high = high;
    }

    /**
     * Names the units, for the message and the log.
     *
     * @param unit the units' name, such as {@code "°"}
     * @return this
     */
    public ThroughRange unit(String unit) {
      m_unit = unit;
      return this;
    }

    @Override
    public Try begin() {
      return new Try() {
        private double m_lowest = Double.POSITIVE_INFINITY;
        private double m_highest = Double.NEGATIVE_INFINITY;

        @Override
        public Progress look(Look look) {
          double reading = m_position.getAsDouble();
          // A reading that isn't a number (NaN) is neither.
          if (reading < m_lowest) {
            m_lowest = reading;
          }
          if (reading > m_highest) {
            m_highest = reading;
          }
          var seen =
              m_lowest > m_highest
                  ? "no reading"
                  : Texts.amount(m_lowest, m_unit) + " to " + Texts.amount(m_highest, m_unit);
          var left = new ArrayList<String>();
          if (m_lowest > m_low) {
            left.add(Texts.amount(m_low, m_unit));
          }
          if (m_highest < m_high) {
            left.add(Texts.amount(m_high, m_unit));
          }
          if (left.isEmpty()) {
            return Progress.pass(seen);
          }
          var ends = String.join(" and ", left);
          return look.last()
              ? Progress.fail(seen, "It has to reach " + ends)
              : Progress.waiting("Move it to " + ends + ". So far: " + seen);
        }
      };
    }

    @Override
    public Reading reading() {
      return Reading.number("Now", m_position, m_unit);
    }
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

  /** A sensor that has to be triggered. Made with {@link Checks#triggered} or {@link Checks#triggeredFor}. */
  public static final class Triggered implements Check {
    private final Trigger m_sensor;
    private String m_title = "Sensor";
    private String m_on = "triggered";
    private String m_off = "released";
    private String m_trigger = "Trigger the sensor";

    private String m_hold = "Keep it triggered";
    private final double m_for;

    private Triggered(BooleanSupplier signal, double seconds) {
      m_sensor = new Trigger(signal);
      m_for = seconds;
    }

    /**
     * Tells the operator to keep it triggered, for {@link Checks#triggeredFor}.
     *
     * @param message what to do
     * @return this
     */
    public Triggered hold(String message) {
      m_hold = message;
      return this;
    }

    /**
     * Sets the title of its light.
     *
     * @param title the title
     * @return this
     */
    public Triggered title(String title) {
      m_title = title;
      return this;
    }

    /**
     * Sets what its light says.
     *
     * @param on when it's triggered
     * @param off when it isn't
     * @return this
     */
    public Triggered words(String on, String off) {
      m_on = on;
      m_off = off;
      return this;
    }

    /**
     * Tells the operator to trigger it.
     *
     * @param message what to do
     * @return this
     */
    public Triggered trigger(String message) {
      m_trigger = message;
      return this;
    }

    @Override
    public Reading reading() {
      return Reading.light(m_title, m_sensor, m_on, m_off);
    }

    @Override
    public Try begin() {
      m_sensor.start();
      return new Try() {
        private double m_since = Double.NaN;
        private double m_longest = Double.NaN;

        @Override
        public Progress look(Look look) {
          if (!m_sensor.getAsBoolean()) {
            m_since = Double.NaN;
          } else if (Double.isNaN(m_since)) {
            m_since = look.now();
          }
          boolean isOn = !Double.isNaN(m_since);
          if (isOn) {
            double held = look.now() - m_since;
            m_longest = Double.isNaN(m_longest) ? held : Math.max(m_longest, held);
            // Not exactly, as times are sums of loops.
            if (m_longest >= m_for - 1e-6) {
              return Progress.pass(m_for > 0 ? measured() : m_on);
            }
          }
          if (!look.last()) {
            return Progress.waiting(isOn ? m_hold : m_trigger);
          }
          return Double.isNaN(m_longest)
              ? Progress.fail("stayed " + m_off, "It never read " + m_on)
              : Progress.fail(measured(), "It has to stay " + m_on + " for " + Texts.amount(m_for, "s"));
        }

        private String measured() {
          return m_on + " for " + Texts.amount(m_longest, "s");
        }
      };
    }
  }

  /**
   * A sensor that has to be triggered and released. Made with {@link Checks#triggeredAndReleased}, {@link
   * Checks#beamBreak} or {@link Checks#pressed}.
   */
  public static final class TriggeredAndReleased implements Check {
    private final Trigger m_sensor;
    private String m_title = "Sensor";
    private String m_on = "triggered";
    private String m_off = "released";
    private String m_trigger = "Trigger the sensor";
    private String m_hold = "Keep it triggered";
    private String m_release = "Now release it";
    private boolean m_sticky;

    private TriggeredAndReleased(BooleanSupplier signal) {
      m_sensor = new Trigger(signal);
    }

    /**
     * For one person alone: the step's question comes after the sensor is released, with what was seen.
     *
     * @return this
     */
    public TriggeredAndReleased sticky() {
      m_sticky = true;
      return this;
    }

    /**
     * Sets the title of its light.
     *
     * @param title the title
     * @return this
     */
    public TriggeredAndReleased title(String title) {
      m_title = title;
      return this;
    }

    /**
     * Sets what its light says.
     *
     * @param on when it's triggered
     * @param off when it isn't
     * @return this
     */
    public TriggeredAndReleased words(String on, String off) {
      m_on = on;
      m_off = off;
      return this;
    }

    /**
     * Tells the operator to trigger it.
     *
     * @param message what to do
     * @return this
     */
    public TriggeredAndReleased trigger(String message) {
      m_trigger = message;
      return this;
    }

    /**
     * Tells the operator to keep it triggered while they answer.
     *
     * @param message what to do
     * @return this
     */
    public TriggeredAndReleased hold(String message) {
      m_hold = message;
      return this;
    }

    /**
     * Tells the operator to release it.
     *
     * @param message what to do
     * @return this
     */
    public TriggeredAndReleased release(String message) {
      m_release = message;
      return this;
    }

    @Override
    public Reading reading() {
      return Reading.light(m_title, m_sensor, m_on, m_off);
    }

    @Override
    public Try begin() {
      m_sensor.start();
      return new Watching();
    }

    private enum Part {
      TRIGGER,
      ANSWER,
      RELEASE,
      SEEN
    }

    private final class Watching implements Try {
      private Part m_part = Part.TRIGGER;
      private double m_began;
      private boolean m_wasOn;
      private String m_measured = "";

      @Override
      public Progress look(Look look) {
        if (m_part == Part.SEEN) {
          return seen(look);
        }
        boolean isOn = m_sensor.getAsBoolean();
        if (isOn && !m_wasOn) {
          m_began = look.now();
        }
        m_wasOn = isOn;

        // One part can end and the next begin in the same look.
        if (m_part == Part.TRIGGER) {
          if (!isOn) {
            return look.last()
                ? Progress.fail("stayed " + m_off, "It never read " + m_on)
                : Progress.waiting(m_trigger);
          }
          m_part = Part.ANSWER;
        }
        if (m_part == Part.ANSWER) {
          // Asked with it still on, unless it's sticky.
          if (!m_sticky && !look.answered()) {
            return isOn ? Progress.ask(m_hold) : Progress.waiting(m_trigger);
          }
          m_part = Part.RELEASE;
        }
        if (isOn) {
          return look.last()
              ? Progress.fail("stayed " + m_on, "It never went back to " + m_off)
              : Progress.waiting(m_release);
        }
        m_measured = m_on + " for " + Texts.seconds(look.now() - m_began) + " s, then " + m_off;
        m_part = Part.SEEN;
        return seen(look);
      }

      private Progress seen(Look look) {
        return look.answered() ? Progress.pass(m_measured) : Progress.ask("Seen: " + m_measured);
      }
    }
  }
}
