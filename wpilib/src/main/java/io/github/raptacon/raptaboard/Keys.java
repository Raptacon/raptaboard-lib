package io.github.raptacon.raptaboard;

import java.util.List;

/** One Stream Deck key, or several made together, as {@link Widgets#choices} does. For {@link Page#deck}. */
public interface Keys {
  /**
   * The keys, in order.
   *
   * @return the keys
   */
  List<Widget> keys();
}
