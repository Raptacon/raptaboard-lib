package io.github.raptacon.raptaboard;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;

import io.github.raptacon.raptaboard.Elastic.Notification;
import io.github.raptacon.raptaboard.Elastic.NotificationLevel;
import org.junit.jupiter.api.Test;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;

/** The same calls, defaults and messages as ElasticLib's own file. */
// Tests written by Claude.
class ElasticTest extends Tables {
  @Test
  void aTabAskedForTwiceCountsTwice() {
    var topic = NetworkTableInstance.getDefault().getStringTopic("/Elastic/SelectedTab");
    try (var asked = topic.subscribe("", PubSubOption.KEEP_DUPLICATES, PubSubOption.SEND_ALL)) {
      Elastic.selectTab("Climb");
      Elastic.selectTab("Climb");
      Elastic.selectTab(2);
      assertArrayEquals(new String[] {"Climb", "Climb", "2"}, asked.readQueueValues());
    }
  }

  @Test
  void aMessage() {
    var topic = NetworkTableInstance.getDefault().getStringTopic("/Elastic/RobotNotifications");
    try (var messages = topic.subscribe("")) {
      Elastic.sendNotification(new Notification(NotificationLevel.ERROR, "Brownout", "7 V", 500, 400, -1));
      // Elastic takes a whole number for the time only, and one with a decimal point for the sizes only.
      assertEquals(
          "{\"level\":\"ERROR\",\"title\":\"Brownout\",\"description\":\"7 V\","
              + "\"displayTime\":500,\"width\":400.0,\"height\":-1.0}",
          messages.get());
    }
    try (var messages = m_nt.getStringTopic("/Elastic/RobotNotifications").subscribe("")) {
      raptaboard().sendNotification(new Notification().withTitle("Hi").withDisplaySeconds(1.5).withWidth(300));
      assertEquals(
          "{\"level\":\"INFO\",\"title\":\"Hi\",\"description\":\"\","
              + "\"displayTime\":1500,\"width\":300.0,\"height\":-1.0}",
          messages.get());
    }
  }

  @Test
  void everyWayToSetIt() {
    var usual = new Notification(NotificationLevel.WARNING, "T", "D");
    assertEquals(3000, usual.getDisplayTimeMillis());
    assertEquals(350, usual.getWidth());
    assertEquals(-1, usual.getHeight());
    assertEquals(5, new Notification(NotificationLevel.INFO, "T", "D", 5).getDisplayTimeMillis());
    assertEquals(9, new Notification(NotificationLevel.INFO, "T", "D", 10.0, 9.0).getHeight());

    var set = new Notification();
    set.setLevel(NotificationLevel.ERROR);
    set.setTitle("T");
    set.setDescription("D");
    set.setDisplayTimeSeconds(2);
    set.setWidth(10);
    set.setHeight(20);
    var chained =
        new Notification()
            .withLevel(NotificationLevel.ERROR)
            .withTitle("T")
            .withDescription("D")
            .withDisplayMilliseconds(2000)
            .withWidth(10)
            .withHeight(20);
    assertEquals(set.toJson(), chained.toJson());
    assertEquals(
        "ERROR T D", chained.getLevel() + " " + chained.getTitle() + " " + chained.getDescription());
    assertEquals(0, chained.withNoAutoDismiss().getDisplayTimeMillis());
    assertEquals(-1, chained.withAutomaticHeight().getHeight());
  }
}
