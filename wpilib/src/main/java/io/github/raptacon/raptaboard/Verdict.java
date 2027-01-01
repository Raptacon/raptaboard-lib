package io.github.raptacon.raptaboard;

/** Who decides a step that has a check. */
public enum Verdict {
  /** The robot's check. */
  ROBOT,
  /** The operator, once the check is finished, whatever it found. */
  OPERATOR,
  /** Both have to say yes. */
  BOTH
}
