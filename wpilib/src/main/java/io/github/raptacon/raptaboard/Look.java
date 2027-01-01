package io.github.raptacon.raptaboard;

/**
 * What a check is told each loop.
 *
 * @param now the time, seconds
 * @param answered the operator has said yes to the step's question
 * @param last the step's time is up: pass or fail now, or the step fails
 */
public record Look(double now, boolean answered, boolean last) {}
