package io.github.raptacon.raptaboard;

import java.util.LinkedHashMap;
import org.wpilib.networktables.NetworkTableInstance;
import org.wpilib.networktables.PubSubOption;
import org.wpilib.networktables.StringPublisher;

/**
 * Choosing a tab and sending notifications, with the names, defaults and behavior of ElasticLib's own {@code
 * Elastic.java}. Code that uses that file only changes its import, and works with both dashboards. New code can use the
 * same two on {@link Raptaboard}.
 *
 * <p>The names are from ElasticLib, part of the Elastic dashboard by Gold87 and other contributors (MIT license).
 */
public final class Elastic {
  /** Sends both, on one NetworkTables. */
  static final class Sender {
    private final StringPublisher m_tab;
    private final StringPublisher m_notification;

    Sender(NetworkTableInstance nt) {
      // Asking for the same tab twice counts twice.
      m_tab =
          nt.getStringTopic("/Elastic/SelectedTab")
              .publish(PubSubOption.SEND_ALL, PubSubOption.KEEP_DUPLICATES);
      m_notification =
          nt.getStringTopic("/Elastic/RobotNotifications")
              .publish(PubSubOption.SEND_ALL, PubSubOption.KEEP_DUPLICATES);
    }

    void selectTab(String tab) {
      m_tab.set(tab);
    }

    void sendNotification(Notification notification) {
      m_notification.set(notification.toJson());
    }
  }

  private static final Sender sender = new Sender(NetworkTableInstance.getDefault());

  private Elastic() {}

  /** How serious a notification is, which picks its color and icon. */
  public enum NotificationLevel {
    /** Something to know. */
    INFO,
    /** Something to look at. */
    WARNING,
    /** Something that's wrong. */
    ERROR
  }

  /**
   * Shows a message over the dashboard.
   *
   * @param notification the message
   */
  public static void sendNotification(Notification notification) {
    try {
      sender.sendNotification(notification);
    } catch (IllegalArgumentException e) {
      // As ElasticLib does: a message is never worth stopping for.
      e.printStackTrace();
    }
  }

  /**
   * Shows a tab of the dashboard. If there's none with this name, nothing changes.
   *
   * @param tabName the tab's name, or its place counted from 0, such as "2"
   */
  public static void selectTab(String tabName) {
    sender.selectTab(tabName);
  }

  /**
   * Shows a tab of the dashboard. If there are fewer, nothing changes.
   *
   * @param tabIndex the tab's place, counted from 0
   */
  public static void selectTab(int tabIndex) {
    selectTab(Integer.toString(tabIndex));
  }

  /** A message over the dashboard. */
  public static class Notification {
    private NotificationLevel level;
    private String title;
    private String description;
    private int displayTimeMillis;
    private double width;
    private double height;

    /** An empty message, to fill in. */
    public Notification() {
      this(NotificationLevel.INFO, "", "");
    }

    /**
     * Sets everything.
     *
     * @param level how serious it is
     * @param title its title
     * @param description the text under it
     * @param displayTimeMillis how long it shows, milliseconds; 0 stays until it's closed
     * @param width its width, pixels
     * @param height its height, pixels; -1 fits the text
     */
    public Notification(
        NotificationLevel level,
        String title,
        String description,
        int displayTimeMillis,
        double width,
        double height) {
      this.level = level;
      this.title = title;
      this.description = description;
      this.displayTimeMillis = displayTimeMillis;
      this.width = width;
      this.height = height;
    }

    /**
     * Shows for 3 seconds, as high as its text.
     *
     * @param level how serious it is
     * @param title its title
     * @param description the text under it
     */
    public Notification(NotificationLevel level, String title, String description) {
      this(level, title, description, 3000, 350, -1);
    }

    /**
     * Shows as long as you say, as high as its text.
     *
     * @param level how serious it is
     * @param title its title
     * @param description the text under it
     * @param displayTimeMillis how long it shows, milliseconds; 0 stays until it's closed
     */
    public Notification(
        NotificationLevel level, String title, String description, int displayTimeMillis) {
      this(level, title, description, displayTimeMillis, 350, -1);
    }

    /**
     * Shows for 3 seconds, as big as you say.
     *
     * @param level how serious it is
     * @param title its title
     * @param description the text under it
     * @param width its width, pixels
     * @param height its height, pixels; -1 fits the text
     */
    public Notification(
        NotificationLevel level, String title, String description, double width, double height) {
      this(level, title, description, 3000, width, height);
    }

    /**
     * Sets how serious it is.
     *
     * @param level the level
     */
    public void setLevel(NotificationLevel level) {
      this.level = level;
    }

    /**
     * Returns how serious it is.
     *
     * @return the level
     */
    public NotificationLevel getLevel() {
      return level;
    }

    /**
     * Sets its title.
     *
     * @param title the title
     */
    public void setTitle(String title) {
      this.title = title;
    }

    /**
     * Returns its title.
     *
     * @return the title
     */
    public String getTitle() {
      return title;
    }

    /**
     * Sets the text under the title.
     *
     * @param description the text
     */
    public void setDescription(String description) {
      this.description = description;
    }

    /**
     * Returns the text under the title.
     *
     * @return the text
     */
    public String getDescription() {
      return description;
    }

    /**
     * Sets how long it shows.
     *
     * @param seconds the time, seconds; 0 stays until it's closed
     */
    public void setDisplayTimeSeconds(double seconds) {
      setDisplayTimeMillis((int) Math.round(seconds * 1000));
    }

    /**
     * Sets how long it shows.
     *
     * @param displayTimeMillis the time, milliseconds; 0 stays until it's closed
     */
    public void setDisplayTimeMillis(int displayTimeMillis) {
      this.displayTimeMillis = displayTimeMillis;
    }

    /**
     * Returns how long it shows.
     *
     * @return the time, milliseconds
     */
    public int getDisplayTimeMillis() {
      return displayTimeMillis;
    }

    /**
     * Sets its width.
     *
     * @param width the width, pixels
     */
    public void setWidth(double width) {
      this.width = width;
    }

    /**
     * Returns its width.
     *
     * @return the width, pixels
     */
    public double getWidth() {
      return width;
    }

    /**
     * Sets its height.
     *
     * @param height the height, pixels; -1 fits the text
     */
    public void setHeight(double height) {
      this.height = height;
    }

    /**
     * Returns its height.
     *
     * @return the height, pixels
     */
    public double getHeight() {
      return height;
    }

    /**
     * Sets how serious it is.
     *
     * @param level the level
     * @return this
     */
    public Notification withLevel(NotificationLevel level) {
      setLevel(level);
      return this;
    }

    /**
     * Sets its title.
     *
     * @param title the title
     * @return this
     */
    public Notification withTitle(String title) {
      setTitle(title);
      return this;
    }

    /**
     * Sets the text under the title.
     *
     * @param description the text
     * @return this
     */
    public Notification withDescription(String description) {
      setDescription(description);
      return this;
    }

    /**
     * Sets how long it shows.
     *
     * @param seconds the time, seconds; 0 stays until it's closed
     * @return this
     */
    public Notification withDisplaySeconds(double seconds) {
      setDisplayTimeSeconds(seconds);
      return this;
    }

    /**
     * Sets how long it shows.
     *
     * @param displayTimeMillis the time, milliseconds; 0 stays until it's closed
     * @return this
     */
    public Notification withDisplayMilliseconds(int displayTimeMillis) {
      setDisplayTimeMillis(displayTimeMillis);
      return this;
    }

    /**
     * Sets its width.
     *
     * @param width the width, pixels
     * @return this
     */
    public Notification withWidth(double width) {
      setWidth(width);
      return this;
    }

    /**
     * Sets its height.
     *
     * @param height the height, pixels; -1 fits the text
     * @return this
     */
    public Notification withHeight(double height) {
      setHeight(height);
      return this;
    }

    /**
     * Makes it as high as its text.
     *
     * @return this
     */
    public Notification withAutomaticHeight() {
      setHeight(-1);
      return this;
    }

    /**
     * Shows it until someone closes it.
     *
     * @return this
     */
    public Notification withNoAutoDismiss() {
      setDisplayTimeMillis(0);
      return this;
    }

    /**
     * The message as both dashboards read it. Elastic reads the time only as a whole number, and the sizes only with a
     * decimal point.
     */
    String toJson() {
      var message = new LinkedHashMap<String, Object>();
      message.put("level", level.name());
      message.put("title", title);
      message.put("description", description);
      message.put("displayTime", displayTimeMillis);
      message.put("width", width);
      message.put("height", height);
      return Json.write(message);
    }
  }
}
