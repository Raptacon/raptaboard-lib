package io.github.raptacon.raptaboard;

import java.util.List;

/**
 * What a step that runs motors is told each loop.
 *
 * @param pressed the step's button is down
 * @param blocked why its motors can't run now; empty when they can
 * @param stopped something else ended its command since the last loop
 * @param also other commands that started while its motors ran
 * @param failed what its command stopped with; empty if nothing
 */
record Hands(boolean pressed, String blocked, boolean stopped, List<String> also, String failed) {
  static Hands blocked(String why) {
    return new Hands(false, why, false, List.of(), "");
  }
}
