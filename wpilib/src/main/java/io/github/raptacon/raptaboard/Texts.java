package io.github.raptacon.raptaboard;

import java.math.BigDecimal;
import java.math.MathContext;
import java.math.RoundingMode;
import java.util.Locale;

/** Numbers as the operator reads them, the same in every language. */
final class Texts {
  private Texts() {}

  /** A number with as many digits as it needs, 6 at most: 2000, 0.5. Python's and C's %g. */
  static String number(double value) {
    return digits(value, 6);
  }

  /** A reading with 4 digits at most, and its unit. */
  static String amount(double value, String unit) {
    var text = digits(value, 4);
    // "1.0 turns" reads right, "1 turns" doesn't.
    return ((text.equals("1") && !unit.isEmpty() ? "1.0" : text) + " " + unit).stripTrailing();
  }

  /** Seconds, as 1.5. */
  static String seconds(double value) {
    return new BigDecimal(value).setScale(1, RoundingMode.HALF_EVEN).toPlainString();
  }

  private static String digits(double value, int most) {
    if (Double.isNaN(value)) {
      return "nan";
    }
    if (Double.isInfinite(value)) {
      return value > 0 ? "inf" : "-inf";
    }
    if (value == 0) {
      return 1 / value < 0 ? "-0" : "0";
    }
    var rounded = new BigDecimal(value).round(new MathContext(most, RoundingMode.HALF_EVEN));
    int exponent = rounded.precision() - rounded.scale() - 1;
    if (exponent >= -4 && exponent < most) {
      return rounded.stripTrailingZeros().toPlainString();
    }
    var digits = rounded.movePointLeft(exponent).stripTrailingZeros().toPlainString();
    return String.format(Locale.ROOT, "%se%s%02d", digits, exponent < 0 ? "-" : "+", Math.abs(exponent));
  }
}
