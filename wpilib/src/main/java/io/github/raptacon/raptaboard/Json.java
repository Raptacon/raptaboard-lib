package io.github.raptacon.raptaboard;

import io.avaje.json.JsonException;
import io.avaje.json.mapper.JsonMapper;
import io.avaje.json.stream.JsonStream;
import java.util.Map;

/** Maps and lists to JSON and back, with the library that WPILib uses itself. */
final class Json {
  // Without these it leaves out empty lists and nulls, such as the groups of a page that has none.
  private static final JsonMapper MAPPER =
      JsonMapper.builder()
          .jsonStream(JsonStream.builder().serializeEmpty(true).serializeNulls(true).build())
          .build();

  private Json() {}

  /**
   * Writes a value.
   *
   * @throws IllegalArgumentException for what JSON can't hold, such as a number that isn't one
   */
  static String write(Object value) {
    check(value);
    return MAPPER.toJson(value);
  }

  /** Checks that JSON can hold a value: text, numbers, booleans, and lists and maps of them. */
  static void check(Object value) {
    switch (value) {
      case null -> {}
      case String text -> {}
      case Boolean bool -> {}
      case Number number -> {
        if (!Double.isFinite(number.doubleValue())) {
          // The mapper would write it as text.
          throw new IllegalArgumentException(number + " isn't a number that can be sent");
        }
      }
      case Map<?, ?> map -> map.values().forEach(Json::check);
      case Iterable<?> list -> list.forEach(Json::check);
      default ->
          throw new IllegalArgumentException(
              "a " + value.getClass().getSimpleName() + " can't be sent");
    }
  }

  /** Reads an object, or returns null if the text isn't one. */
  static Map<String, Object> readObject(String text) {
    try {
      return MAPPER.fromJsonObject(text);
    } catch (JsonException | IllegalStateException | ClassCastException e) {
      return null;
    }
  }
}
