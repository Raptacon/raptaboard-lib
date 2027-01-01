package io.github.raptacon.raptaboard;

import static io.github.raptacon.raptaboard.Checks.*;
import static io.github.raptacon.raptaboard.PageTest.mistake;
import static io.github.raptacon.raptaboard.Widgets.graph;
import static io.github.raptacon.raptaboard.Widgets.label;
import static io.github.raptacon.raptaboard.Widgets.light;
import static org.junit.jupiter.api.Assertions.assertEquals;

import java.util.Arrays;
import java.util.List;
import java.util.Map;
import org.junit.jupiter.api.Test;

/** Describing checklists, and the mistakes that are caught. What the dashboard gets is in SameOutputTest. */
// Tests written by Claude.
class ChecklistTest {
  private static Checklist list() {
    return new Checklist("list", "List");
  }

  /** What's wrong with a list, which can take until it's added. */
  private static void wrong(String says, Checklist list) {
    mistake(
        says,
        () -> {
          list.check();
          list.toMap();
        });
  }

  /** A list that has this step. */
  private static <S extends Step<S>> Checklist with(S step) {
    var list = list();
    list.add(step);
    return list;
  }

  private static Step.Watch watch() {
    return Step.watch("it", "Do it", seen(() -> true));
  }

  private static Step.Enter enter() {
    return Step.enter("it", "Do it");
  }

  private static Step.Confirm confirm() {
    return Step.confirm("it", "Do it");
  }

  @Test
  void mistakes() {
    mistake("small letters", () -> new Checklist("After match", "A"));
    mistake("needs a title", () -> new Checklist("a", " "));
    mistake("at most 40", () -> list().version("x".repeat(41)));
    mistake("needs a title", () -> list().confirm("it", ""));
    mistake("small letters", () -> list().confirm("It", "It"));
    mistake("needs a check", () -> list().watch("it", "It", null));
    wrong("1 to 80", with(confirm()).skipReasons(" "));
    wrong("1 to 80", with(confirm().skipReasons("x".repeat(81))));
    wrong("start with \"/\"", with(confirm().live("Telemetry/x")));
    wrong("needs a question", with(watch().verdict(Verdict.BOTH)));
    wrong("has no question", with(watch().ask("Ok?").verdict(Verdict.ROBOT)));
    wrong("more than 0", with(watch().limit(0)));
    wrong("more than 0", with(watch().limit(Double.NaN)));
    wrong("at most 600", with(watch().limit(601)));
    wrong("above high", with(enter().range(5, 1)));
    wrong("twice", with(enter().choices("a", "a")));
    wrong("only for a number", with(enter().choices("a").unit("V")));
    wrong("not both", with(enter().choices("a").words()));
    wrong("on top of", with(confirm().widgets(light("/a").at(0, 0), light("/b").at(0, 0))));
    wrong("outside", with(confirm().widgets(light("/a").size(25, 1))));
  }

  @Test
  void mistakesBetweenStepsAndLists() {
    var a = with(confirm());
    var b = new Checklist("b", "B");
    mistake("already has a step", () -> a.confirm("it", "Again"));
    wrong("no steps", b);
    b.sublist(a);
    mistake("already has the list", () -> b.sublist(a));
    mistake("contain itself", () -> a.sublist(b));
    mistake("already has a step", () -> b.sublist(with(confirm())));
    var outer = new Checklist("outer", "Outer");
    outer.sublist(b);
    outer.sublist(with(confirm()));
    wrong("Two different checklists", outer);
  }

  @Test
  void mistakesInTheirPages() {
    var page = new Page("arm", "Arm");
    var list = with(confirm()).page(page);
    wrong("has no widgets", list);
    page.row(label("a"));
    list.check();
    var other = new Page("arm", "Another arm");
    other.row(label("b"));
    list.confirm("spin", "Spin it").page(other);
    wrong("two different pages", list);
  }

  @Test
  void aStepsGraphShowsEnoughToReview() {
    var checklist = list();
    var still = seen(() -> true).message("Wait");
    checklist.confirm("usual", "Look").widgets(graph("/a"));
    checklist
        .confirm("own", "Look")
        .widgets(graph("/a").setting("time_displayed", 5.0).setting("history_kept", 20.0));
    checklist.watch("long", "Watch", still).limit(60).widgets(graph("/a"));
    checklist.watch("longest", "Watch", still).limit(600).widgets(graph("/a"));
    checklist.watch("short", "Watch", still).limit(60).widgets(graph("/a").setting("time_displayed", 5.0));
    checklist.watch("longer", "Watch", still).limit(60).widgets(graph("/a").setting("time_displayed", 90.0));
    var shown =
        steps(checklist).stream()
            .map(step -> (Map<?, ?>) ((Map<?, ?>) ((List<?>) step.get("widgets")).get(0)).get("properties"))
            .map(each -> List.of(each.get("time_displayed"), each.get("history_kept")))
            .toList();
    assertEquals(
        List.of(
            List.of(30.0, 300.0),
            List.of(5.0, 20.0),
            List.of(75.0, 300.0),
            List.of(615.0, 300.0),
            List.of(60.0, 300.0),
            List.of(90.0, 300.0)),
        shown);
  }

  @Test
  void whichStepsWaitForTheOperator() {
    var turned = moved(() -> 0, 1);
    var checklist = list();
    checklist.watch("a", "A", turned);
    checklist.watch("b", "B", within(() -> 0, 1, 1)).ask("Did it?");
    checklist.watch("c", "C", turned).acknowledge(false);
    checklist.watch("d", "D", seen(() -> true));
    checklist.watch("e", "E", seen(() -> true)).acknowledge(true);
    assertEquals(
        Arrays.asList(true, true, null, null, true),
        steps(checklist).stream().map(step -> step.get("acknowledge")).toList());
  }

  @SuppressWarnings("unchecked")
  private static List<Map<String, Object>> steps(Checklist list) {
    return (List<Map<String, Object>>) list.toMap().get("steps");
  }
}
