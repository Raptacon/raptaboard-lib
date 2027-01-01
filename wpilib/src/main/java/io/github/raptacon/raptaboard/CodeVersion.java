package io.github.raptacon.raptaboard;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HexFormat;
import java.util.List;
import java.util.concurrent.TimeUnit;
import org.wpilib.framework.RobotBase;

/**
 * Which code this is: the git branch and commit, and whether it has changes that aren't committed. The simulator asks
 * git. A robot has no git, so there it's what the build saved in the program, if the project's build.gradle does that.
 */
final class CodeVersion {
  /** Written by a few lines of build.gradle, which the example robots have. */
  private static final String SAVED = "/raptaboard-code.txt";

  private CodeVersion() {}

  /** The version, such as {@code main @ 4a40603 (uncommitted code 3f2a1b)}. Empty if it isn't known. */
  static String find() {
    return RobotBase.isReal() ? saved(SAVED) : fromGit(new File("").getAbsoluteFile());
  }

  static String saved(String name) {
    try (var file = CodeVersion.class.getResourceAsStream(name)) {
      return file == null ? "" : text(file.readAllBytes());
    } catch (IOException e) {
      return "";
    }
  }

  static String fromGit(File folder) {
    try {
      // Only files git knows count as changes.
      boolean changed = !text(git(folder, "status", "--porcelain", "--untracked-files=no")).isEmpty();
      var branch = text(git(folder, "rev-parse", "--abbrev-ref", "HEAD"));
      var commit = text(git(folder, "rev-parse", "HEAD")).substring(0, 7);
      var edits =
          changed
              // raptaboard looks for these words to show it in orange.
              ? " (uncommitted code "
                  + shortHash(git(folder, "diff", "HEAD", "--binary", "--no-color", "--no-ext-diff"))
                  + ")"
              : "";
      return (branch.equals("HEAD") ? "" : branch + " @ ") + commit + edits;
    } catch (IOException | IndexOutOfBoundsException e) {
      return ""; // No git, or no repository.
    } catch (InterruptedException e) {
      Thread.currentThread().interrupt();
      return "";
    }
  }

  private static String text(byte[] output) {
    return new String(output, StandardCharsets.UTF_8).strip();
  }

  private static byte[] git(File folder, String... args) throws IOException, InterruptedException {
    var command = new ArrayList<>(List.of("git"));
    command.addAll(List.of(args));
    var git =
        new ProcessBuilder(command)
            .directory(folder)
            .redirectError(ProcessBuilder.Redirect.DISCARD)
            .start();
    try {
      var output = git.getInputStream().readAllBytes();
      if (!git.waitFor(5, TimeUnit.SECONDS) || git.exitValue() != 0) {
        throw new IOException("git failed");
      }
      return output;
    } finally {
      git.destroy();
    }
  }

  private static String shortHash(byte[] content) {
    try {
      var hash = MessageDigest.getInstance("SHA-256").digest(content);
      return HexFormat.of().formatHex(hash).substring(0, 6);
    } catch (NoSuchAlgorithmException e) {
      throw new IllegalStateException(e); // Every Java has it.
    }
  }
}
