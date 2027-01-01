package io.github.raptacon.raptaboard;

import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;

/** What ElasticLib has, with the same names. It works with raptaboard and Elastic. */
public final class Elastic {
  private static final StringPublisher selectedTab =
      NetworkTableInstance.getDefault()
          .getStringTopic("/Elastic/SelectedTab")
          .publish(PubSubOption.KEEP_DUPLICATES);

  private Elastic() {}

  /**
   * Shows a tab of the dashboard. If there's none with this name, nothing changes.
   *
   * @param tabName the tab's name, or its place counted from 0, such as "2"
   */
  public static void selectTab(String tabName) {
    selectedTab.set(tabName);
  }

  /**
   * Shows a tab of the dashboard. If there are fewer, nothing changes.
   *
   * @param tabIndex the tab's place, counted from 0
   */
  public static void selectTab(int tabIndex) {
    selectTab(Integer.toString(tabIndex));
  }
}
