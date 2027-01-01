package io.github.raptacon.raptaboard;

import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Map;
import java.util.stream.Collectors;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.wpilib.networktables.NetworkTableInstance;

/** Gives each test NetworkTables of its own, with nothing on the network. */
// Tests written by Claude.
abstract class Tables {
  /** The files that every language's tests share. */
  static final Path CONFORMANCE = Path.of(System.getProperty("raptaboard.conformance"));

  NetworkTableInstance m_nt;

  /** The time for the library, seconds. */
  double m_now;

  @BeforeEach
  void startTables() {
    m_nt = NetworkTableInstance.create();
    m_nt.startLocal();
  }

  @AfterEach
  void stopTables() {
    m_nt.close();
  }

  Raptaboard raptaboard() {
    return new Raptaboard("", m_nt, () -> m_now);
  }

  /** The JSON of a topic. Empty if it isn't there. */
  Map<String, Object> read(String topic) {
    try (var subscriber = m_nt.getStringTopic(topic).subscribeEx("json", "{}")) {
      return Json.readObject(subscriber.get());
    }
  }

  static String file(String name) {
    try {
      return Files.readString(CONFORMANCE.resolve(name));
    } catch (IOException e) {
      throw new UncheckedIOException(e);
    }
  }

  /** The same with every number as a double, so that 1 and 1.0 are equal, as they are in JSON. */
  static Object plain(Object value) {
    return switch (value) {
      case null -> "null";
      case Number number -> number.doubleValue();
      case List<?> list -> list.stream().map(Tables::plain).toList();
      case Map<?, ?> map ->
          map.entrySet().stream().collect(Collectors.toMap(Map.Entry::getKey, each -> plain(each.getValue())));
      default -> value;
    };
  }
}
