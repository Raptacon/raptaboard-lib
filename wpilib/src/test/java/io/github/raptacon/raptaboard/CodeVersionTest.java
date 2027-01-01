package io.github.raptacon.raptaboard;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Which code the simulator runs, and numbers as text. */
// Tests written by Claude.
class CodeVersionTest {
  private static void git(Path folder, String... args) throws IOException, InterruptedException {
    var command =
        new ArrayList<>(
            List.of(
                "git", "-c", "user.name=Test", "-c", "user.email=test@example.com", "-c", "commit.gpgsign=false"));
    command.addAll(List.of(args));
    var git = new ProcessBuilder(command).directory(folder.toFile()).redirectErrorStream(true).start();
    var said = new String(git.getInputStream().readAllBytes());
    assertEquals(0, git.waitFor(), said);
  }

  @Test
  void fromGit(@TempDir Path folder) throws IOException, InterruptedException {
    assertEquals("", CodeVersion.fromGit(folder.toFile()));
    git(folder, "init", "-b", "pit");
    var code = folder.resolve("Robot.java");
    Files.writeString(code, "a");
    git(folder, "add", ".");
    git(folder, "commit", "-m", "first");
    var clean = CodeVersion.fromGit(folder.toFile());
    assertTrue(clean.matches("pit @ [0-9a-f]{7}"), clean);
    Files.writeString(code, "b");
    var changed = CodeVersion.fromGit(folder.toFile());
    assertTrue(changed.startsWith(clean) && changed.matches(".* \\(uncommitted code [0-9a-f]{6}\\)"), changed);
    assertEquals(changed, CodeVersion.fromGit(folder.toFile()), "nothing new");
    Files.writeString(code, "c");
    assertNotEquals(changed, CodeVersion.fromGit(folder.toFile()), "other code, also uncommitted");
  }

  @Test
  void savedByTheBuild() {
    assertEquals("pit @ 4a40603", CodeVersion.saved("/saved-code.txt"));
    assertEquals("", CodeVersion.saved("/raptaboard-code.txt"), "a project that doesn't save it");
  }

  /** As Python's and C's %g write them. */
  @Test
  void numbersAsText() {
    assertEquals("2000", Texts.number(2000));
    assertEquals("0.5", Texts.number(0.5));
    assertEquals("1e+06", Texts.number(1e6));
    assertEquals("1.5e-05", Texts.number(0.000015));
    assertEquals("0", Texts.number(0));
    assertEquals("1.0 turns", Texts.amount(1, "turns"));
    assertEquals("1", Texts.amount(1, ""));
    assertEquals("1.235e+04 rpm", Texts.amount(12346, "rpm"));
    assertEquals("nan V", Texts.amount(Double.NaN, "V"));
    assertEquals("-inf", Texts.amount(Double.NEGATIVE_INFINITY, ""));
    assertEquals("0.2", Texts.seconds(0.25));
  }
}
