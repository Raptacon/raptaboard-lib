package io.github.raptacon.raptaboard;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.net.URI;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.regex.Pattern;
import javax.tools.DiagnosticCollector;
import javax.tools.JavaFileObject;
import javax.tools.SimpleJavaFileObject;
import javax.tools.ToolProvider;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Compiles the robot in docs/api.md, so that the page can't promise what doesn't work. */
// Tests written by Claude.
class DocsTest {
  /** What the page leaves out: the usual imports, and the robot's own subsystems. */
  private static final String BEFORE =
      """
      import io.github.raptacon.raptaboard.*;
      import org.wpilib.command2.*;
      import org.wpilib.driverstation.Gamepad.Button;
      import org.wpilib.framework.TimedRobot;
      """;

  private static final String AFTER =
      """
      class Shooter extends SubsystemBase {
        double getSpeed() { return 0; }
        Command followSetpoint() { return run(() -> {}); }
        Command spinAt(double rpm) { return run(() -> {}); }
      }
      class Feeder extends SubsystemBase {
        boolean isBlocked() { return false; }
      }
      """;

  @Test
  void theExampleCompiles(@TempDir Path folder) throws IOException {
    var page = Files.readString(Tables.CONFORMANCE.resolveSibling("docs").resolve("api.md"));
    var block = Pattern.compile("```java\\n(.*?public class Robot .*?)```", Pattern.DOTALL).matcher(page);
    assertTrue(block.find(), "the example has gone");
    var code = BEFORE + block.group(1) + AFTER;
    var source =
        new SimpleJavaFileObject(URI.create("string:///Robot.java"), JavaFileObject.Kind.SOURCE) {
          @Override
          public CharSequence getCharContent(boolean ignoreEncodingErrors) {
            return code;
          }
        };
    var errors = new DiagnosticCollector<JavaFileObject>();
    var options = List.of("-d", folder.toString(), "-proc:none", "-classpath", System.getProperty("java.class.path"));
    ToolProvider.getSystemJavaCompiler().getTask(null, null, errors, options, null, List.of(source)).call();
    var mistakes =
        errors.getDiagnostics().stream()
            .filter(each -> each.getKind() == javax.tools.Diagnostic.Kind.ERROR)
            .map(Object::toString)
            .toList();
    assertEquals(List.of(), mistakes);
  }
}
