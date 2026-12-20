#include <gio/gio.h>
#include <libnotify/notify.h>
#include "indicator.h"
#include "notification.h"
#include "notifications-mock.h"
#include "volume-control-mock.h"
#include "volume-warning-mock.h"
#include "test-dbus.h"

typedef struct
{
    NotificationsMock *pNotifications;
} NotificationsFixture;

typedef struct
{
    Options *pOptions;
    VolumeControl *pVolumeControl;
    VolumeWarning *pVolumeWarning;
    IndicatorSound *pIndicator;
} TestObjects;

static TestDbus *m_pTestBus = NULL;
static GDBusConnection *m_pSession = NULL;

static gboolean onTimeout (gpointer pUserData)
{
    GMainLoop *pLoop = pUserData;
    g_main_loop_quit (pLoop);

    return G_SOURCE_REMOVE;
}

static void runLoopFor (guint nMilliseconds)
{
    GMainLoop *pLoop = g_main_loop_new (NULL, FALSE);
    g_timeout_add (nMilliseconds, onTimeout, pLoop);
    g_main_loop_run (pLoop);
    g_main_loop_unref (pLoop);
}

static void notificationsFixtureSetup (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    pFixture->pNotifications = notificationsMockNew (NULL);
    GError *pError = NULL;
    gboolean bStarted = notificationsMockStart (pFixture->pNotifications, m_pSession, &pError);
    g_assert_no_error (pError);
    g_assert_true (bStarted);
    gboolean bNotifyInitialized = notify_init ("ayatana-appindicator-sound");
    g_assert_true (bNotifyInitialized);
}

static void notificationsFixtureTeardown (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    gboolean bNotifyInitialized = notify_is_initted ();

    if (bNotifyInitialized)
    {
        notify_uninit ();
    }

    g_clear_pointer (&pFixture->pNotifications, notificationsMockFree);
}

static void testObjectsInit (TestObjects *pObjects)
{
    pObjects->pOptions = g_object_new (OPTIONS_TYPE, NULL);
    VolumeControlMock *pVolumeControlMock = volumeControlMock_new (pObjects->pOptions);
    VolumeWarningMock *pVolumeWarningMock = volumeWarningMock_new (pObjects->pOptions);
    pObjects->pVolumeControl = VOLUME_CONTROL (pVolumeControlMock);
    pObjects->pVolumeWarning = VOLUME_WARNING (pVolumeWarningMock);
    pObjects->pIndicator = indicatorSound_new ();
    indicatorSoundSetDependencies (pObjects->pIndicator, NULL, pObjects->pVolumeControl, pObjects->pOptions, pObjects->pVolumeWarning);
}

static void testObjectsClear (TestObjects *pObjects)
{
    g_clear_object (&pObjects->pIndicator);
    g_clear_object (&pObjects->pVolumeWarning);
    g_clear_object (&pObjects->pVolumeControl);
    g_clear_object (&pObjects->pOptions);
}

static void setMockVolume (TestObjects *pObjects, gdouble fVolume, VolumeControlVolumeReasons eReason)
{
    VolumeControlVolume cValue = {fVolume, eReason};
    volumeControlSetVolume (pObjects->pVolumeControl, &cValue);
}

static void assertNotificationCount (NotificationsFixture *pFixture, guint nExpected)
{
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, nExpected);
    g_ptr_array_unref (pNotifications);
}

static gchar* volumeNotificationBody (guint nBlocks)
{
    GString *pBody = g_string_new ("Speakers\n");

    for (guint nBlock = 0; nBlock < nBlocks; nBlock++)
    {
        g_string_append_unichar (pBody, 0x25FC);
    }

    gchar *sBody = g_string_free (pBody, FALSE);

    return sBody;
}

static void restartNotificationsServer (NotificationsFixture *pFixture, const gchar * const *lCapabilities)
{
    notificationsMockStop (pFixture->pNotifications);
    notificationsMockFree (pFixture->pNotifications);
    pFixture->pNotifications = notificationsMockNew (lCapabilities);
    GError *pError = NULL;
    gboolean bStarted = notificationsMockStart (pFixture->pNotifications, m_pSession, &pError);
    g_assert_no_error (pError);
    g_assert_true (bStarted);
    runLoopFor (50);
    notificationsMockClearNotifications (pFixture->pNotifications);
}

static void testVolumeChanges (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.50, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpstr (pNotification->sAppName, ==, "ayatana-appindicator-sound");
    g_assert_cmpstr (pNotification->sSummary, ==, "Volume");
    g_assert_cmpuint (pNotification->pActions->len, ==, 0);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.60, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.70, VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE);
    runLoopFor (50);
    assertNotificationCount (pFixture, 0);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.80, VOLUME_CONTROL_VOLUME_REASONS_ACCOUNTS_SERVICE_SET);
    runLoopFor (50);
    assertNotificationCount (pFixture, 0);

    testObjectsClear (&cObjects);
}

static void testVolumeNotificationIcons (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    static const gchar *lExpectedIcons[] = {"audio-volume-muted", "audio-volume-low", "audio-volume-low", "audio-volume-low", "audio-volume-medium", "audio-volume-medium", "audio-volume-medium", "audio-volume-medium", "audio-volume-high", "audio-volume-high", "audio-volume-high"};

    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    notificationsMockClearNotifications (pFixture->pNotifications);

    setMockVolume (&cObjects, 0.50, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    assertNotificationCount (pFixture, 1);
    notificationsMockClearNotifications (pFixture->pNotifications);

    for (guint nValue = 0; nValue <= 100; nValue += 10)
    {
        gdouble fVolume = (gdouble) nValue / 100.0;
        setMockVolume (&cObjects, fVolume, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    }

    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, G_N_ELEMENTS (lExpectedIcons));

    for (guint nIndex = 0; nIndex < pNotifications->len; nIndex++)
    {
        NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, nIndex);
        g_assert_cmpstr (pNotification->sAppIcon, ==, lExpectedIcons[nIndex]);
    }

    g_ptr_array_unref (pNotifications);
    testObjectsClear (&cObjects);
}

static void testNotificationIconSelection (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    static const gchar *lExpectedIcons[] = {"audio-volume-muted", "audio-volume-low", "audio-volume-low", "audio-volume-low", "audio-volume-medium", "audio-volume-medium", "audio-volume-medium", "audio-volume-medium", "audio-volume-high", "audio-volume-high", "audio-volume-high"};

    for (guint nValue = 0; nValue <= 100; nValue += 10)
    {
        gdouble fVolume = (gdouble) nValue / 100.0;
        const gchar *sIcon = notificationIcon (fVolume, FALSE);
        g_assert_cmpstr (sIcon, ==, lExpectedIcons[nValue / 10]);
    }

    const gchar *sHighVolumeIcon = notificationIcon (0.5, TRUE);
    g_assert_cmpstr (sHighVolumeIcon, ==, "audio-volume-high");
}

static void testWarningNotificationActions (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    Notification *pWarning = notification_new (NOTIFICATION_KIND_WARNING);

    runLoopFor (50);
    gboolean bShown = notificationShowWarning (pWarning);
    g_assert_true (bShown);

    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpuint (pNotification->pActions->len, ==, 4);

    const gchar *sAction = g_ptr_array_index (pNotification->pActions, 0);
    g_assert_cmpstr (sAction, ==, "ok");
    sAction = g_ptr_array_index (pNotification->pActions, 2);
    g_assert_cmpstr (sAction, ==, "cancel");

    g_ptr_array_unref (pNotifications);
    g_object_unref (pWarning);
}

static void testWarningCapabilitiesUpdateAfterServerRestart (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    static const gchar *lLimitedCapabilities[] = {"body", "body-markup", "icon-static", NULL};
    Notification *pWarning = notification_new (NOTIFICATION_KIND_WARNING);

    runLoopFor (50);
    gboolean bShown = notificationShowWarning (pWarning);
    g_assert_true (bShown);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpuint (pNotification->pActions->len, >, 0);
    g_ptr_array_unref (pNotifications);

    restartNotificationsServer (pFixture, lLimitedCapabilities);
    bShown = notificationShowWarning (pWarning);
    g_assert_false (bShown);
    assertNotificationCount (pFixture, 0);

    restartNotificationsServer (pFixture, NULL);
    bShown = notificationShowWarning (pWarning);
    g_assert_true (bShown);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpuint (pNotification->pActions->len, >, 0);
    g_ptr_array_unref (pNotifications);

    g_object_unref (pWarning);
}

static void testVolumeNotificationAfterServerRestart (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    static const gchar *lLimitedCapabilities[] = {"body", "body-markup", "icon-static", NULL};
    Notification *pVolumeNotification = notification_new (NOTIFICATION_KIND_INFO);

    restartNotificationsServer (pFixture, lLimitedCapabilities);
    notificationShowInfo (pVolumeNotification, VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS, 0.5, FALSE);
    runLoopFor (50);

    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpstr (pNotification->sSummary, ==, "Volume");
    g_assert_cmpuint (pNotification->pActions->len, ==, 0);
    g_ptr_array_unref (pNotifications);

    g_object_unref (pVolumeNotification);
}

static void testVolumeNotificationBody (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    notificationsMockClearNotifications (pFixture->pNotifications);

    setMockVolume (&cObjects, 0.50, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    gchar *sExpectedBody = volumeNotificationBody (10);
    g_assert_cmpstr (pNotification->sBody, ==, sExpectedBody);
    g_free (sExpectedBody);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.90, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    pNotification = g_ptr_array_index (pNotifications, 0);
    sExpectedBody = volumeNotificationBody (18);
    g_assert_cmpstr (pNotification->sBody, ==, sExpectedBody);
    g_free (sExpectedBody);
    g_ptr_array_unref (pNotifications);

    testObjectsClear (&cObjects);
}

static void testAmplifiedVolumeNotificationUsesMaximum (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    optionsSetMaxVolume (cObjects.pOptions, 2.0);
    notificationsMockClearNotifications (pFixture->pNotifications);

    setMockVolume (&cObjects, 1.0, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    gchar *sExpectedBody = volumeNotificationBody (10);
    g_assert_cmpstr (pNotification->sBody, ==, sExpectedBody);
    g_assert_cmpstr (pNotification->sAppIcon, ==, "audio-volume-medium");
    g_free (sExpectedBody);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 1.5, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    pNotification = g_ptr_array_index (pNotifications, 0);
    sExpectedBody = volumeNotificationBody (15);
    g_assert_cmpstr (pNotification->sBody, ==, sExpectedBody);
    g_assert_cmpstr (pNotification->sAppIcon, ==, "audio-volume-high");
    g_free (sExpectedBody);
    g_ptr_array_unref (pNotifications);

    testObjectsClear (&cObjects);
}

static void testHighVolumeNotificationUsesHighIcon (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    notificationsMockClearNotifications (pFixture->pNotifications);

    setMockVolume (&cObjects, 0.50, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    notificationsMockClearNotifications (pFixture->pNotifications);

    volumeWarningMockSetHighVolume (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning), TRUE);
    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    gchar *sExpectedBody = volumeNotificationBody (10);
    g_assert_cmpstr (pNotification->sBody, ==, sExpectedBody);
    g_assert_cmpstr (pNotification->sAppIcon, ==, "audio-volume-high");
    g_free (sExpectedBody);
    g_ptr_array_unref (pNotifications);

    testObjectsClear (&cObjects);
}

static void testSliderVolumeDoesNotNotify (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.60, VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER);
    runLoopFor (50);
    assertNotificationCount (pFixture, 0);

    testObjectsClear (&cObjects);
}

static void testMaxVolumeChangeUpdatesVolumeNotification (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 0.50, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
    g_assert_cmpstr (pNotification->sAppName, ==, "ayatana-appindicator-sound");
    g_assert_cmpstr (pNotification->sSummary, ==, "Volume");
    g_assert_cmpuint (pNotification->pActions->len, ==, 0);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    optionsSetMaxVolume (cObjects.pOptions, 1.5);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    setMockVolume (&cObjects, 1.525, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    g_ptr_array_unref (pNotifications);

    notificationsMockClearNotifications (pFixture->pNotifications);
    optionsSetMaxVolume (cObjects.pOptions, 1.0);
    runLoopFor (50);
    pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    g_assert_cmpuint (pNotifications->len, ==, 1);
    g_ptr_array_unref (pNotifications);

    testObjectsClear (&cObjects);
}

int main (int nArgc, char **pArgv)
{
    g_setenv ("GSETTINGS_SCHEMA_DIR", SCHEMA_DIR, TRUE);
    g_setenv ("GSETTINGS_BACKEND", "memory", TRUE);
    g_test_init (&nArgc, &pArgv, NULL);

    m_pTestBus = testDbusNew ();
    GError *pError = NULL;
    m_pSession = testDbusConnect (m_pTestBus, G_BUS_TYPE_SESSION, &pError);
    g_assert_no_error (pError);
    g_assert_nonnull (m_pSession);

    g_test_add ("/notifications/volume-changes", NotificationsFixture, NULL, notificationsFixtureSetup, testVolumeChanges, notificationsFixtureTeardown);
    g_test_add ("/notifications/volume-icons", NotificationsFixture, NULL, notificationsFixtureSetup, testVolumeNotificationIcons, notificationsFixtureTeardown);
    g_test_add ("/notifications/icon-selection", NotificationsFixture, NULL, notificationsFixtureSetup, testNotificationIconSelection, notificationsFixtureTeardown);
    g_test_add ("/notifications/warning-actions", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningNotificationActions, notificationsFixtureTeardown);
    g_test_add ("/notifications/warning-capabilities-after-restart", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningCapabilitiesUpdateAfterServerRestart, notificationsFixtureTeardown);
    g_test_add ("/notifications/volume-after-restart", NotificationsFixture, NULL, notificationsFixtureSetup, testVolumeNotificationAfterServerRestart, notificationsFixtureTeardown);
    g_test_add ("/notifications/volume-body", NotificationsFixture, NULL, notificationsFixtureSetup, testVolumeNotificationBody, notificationsFixtureTeardown);
    g_test_add ("/notifications/amplified-volume-scale", NotificationsFixture, NULL, notificationsFixtureSetup, testAmplifiedVolumeNotificationUsesMaximum, notificationsFixtureTeardown);
    g_test_add ("/notifications/high-volume-icon", NotificationsFixture, NULL, notificationsFixtureSetup, testHighVolumeNotificationUsesHighIcon, notificationsFixtureTeardown);
    g_test_add ("/notifications/slider-volume-does-not-notify", NotificationsFixture, NULL, notificationsFixtureSetup, testSliderVolumeDoesNotNotify, notificationsFixtureTeardown);
    g_test_add ("/notifications/max-volume-change-updates-notification", NotificationsFixture, NULL, notificationsFixtureSetup, testMaxVolumeChangeUpdatesVolumeNotification, notificationsFixtureTeardown);

    gint nResult = g_test_run ();

    if (m_pSession != NULL)
    {
        g_dbus_connection_close_sync (m_pSession, NULL, NULL);
        g_clear_object (&m_pSession);
    }

    g_clear_pointer (&m_pTestBus, testDbusFree);

    return nResult;
}
