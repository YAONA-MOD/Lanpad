std::shared_ptr<notices::Inbox> notificationInbox;
notices::Access notificationStatus = notices::Access::Allowed;
notices::Batch windowBatch;
double nextNotification = 0;
bool sideNotice() const {
    return feedback == Feedback::WindowsNotice && (media.to || taskCount);
}
Shape bell(double at) const {
    if (!sideNotice())
        return {};
    float f = shapedAlert(at);
    if (f <= .01f)
        return {};
    float r = Layout::compactHeight * .5f * f;
    return {cx - shape(at).half - 10 - r, r, r * 2, r, f, Layout::compactHeight * .5f - r};
}
void systemSignal(const notices::Batch &batch, double at) {
    if (!batch.count || !options[Options::Notifications] || !visible || dialog || down != Outside ||
        notificationStatus != notices::Access::Allowed || (source && source->notificationsMuted()))
        return;
    // New items change only the count, never the dismissal deadline.
    if (alertUntil > at) {
        if (feedback == Feedback::WindowsNotice) {
            windowBatch.add(batch);
            alert.title = windowBatch.label();
            dirty = true;
        }
        return;
    }
    if (at >= nextNotification &&
        flash({0xea8f, batch.label(), L"", -1, 0x95d3ff}, at, Feedback::WindowsNotice)) {
        windowBatch = batch;
        alertUntil = at + 3.2;
        nextNotification = at + 6;
    }
}
void watchWindows(bool enabled) {
    if (!enabled || !options[Options::Notifications] || !visible || !owner || !window ||
        (source && source->notificationsMuted()) || notificationStatus != notices::Access::Allowed) {
        if (notificationInbox)
            notificationInbox->close();
        notificationInbox.reset();
    } else if (!notificationInbox)
        notificationInbox = notices::listen(window);
}
void receiveNotifications(double at) {
    if (!notificationInbox)
        return;
    auto batch = notificationInbox->take(notificationStatus);
    if (notificationStatus != notices::Access::Allowed) {
        watchWindows(false);
        if (feedback == Feedback::WindowsNotice)
            retireAlert(at);
        return;
    }
    QUERY_USER_NOTIFICATION_STATE state{};
    if (batch.count && !blocked(window) && SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        state == QUNS_ACCEPTS_NOTIFICATIONS)
        systemSignal(batch, at);
}