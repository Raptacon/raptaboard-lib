package io.github.raptacon.raptaboard;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;

import org.junit.jupiter.api.Test;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;

// Tests written by Claude.
class ElasticTest {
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
}
