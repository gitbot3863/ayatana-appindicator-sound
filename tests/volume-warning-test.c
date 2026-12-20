#include <gio/gio.h>
#include <libnotify/notify.h>
#include "notification.h"
#include "notifications-mock.h"
#include "volume-warning-mock.h"
#include "test-dbus.h"

typedef struct
{
    NotificationsMock *pNotifications;
} NotificationsFixture;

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

static VolumeWarningMock* warningMockNew (Options **ppOptions)
{
    *ppOptions = g_object_new (OPTIONS_TYPE, NULL);
    VolumeWarningMock *pWarning = volumeWarningMock_new (*ppOptions);

    return pWarning;
}

static void warningMockFree (Options **ppOptions, VolumeWarningMock **ppWarning)
{
    g_clear_object (ppWarning);
    g_clear_object (ppOptions);
}

static void activateWarning (Options *pOptions, VolumeWarningMock *pWarning)
{
    optionsSetLoudVolume (pOptions, PA_VOLUME_NORM / 2);
    volumeWarningSetHeadphonesActive (VOLUME_WARNING (pWarning), TRUE);
    volumeWarningMockSetOutputVolume (pWarning, PA_VOLUME_NORM);
    volumeWarningMockSetMultimediaActive (pWarning, TRUE);
}

static gboolean waitForWarningNotification (NotificationsFixture *pFixture, guint *pnNotificationId)
{
    gint64 nCurrentTime = g_get_monotonic_time ();
    gint64 nDeadline = nCurrentTime + (2 * G_USEC_PER_SEC);

    while (nCurrentTime < nDeadline)
    {
        GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
        gboolean bFound = FALSE;

        for (guint nIndex = 0; nIndex < pNotifications->len; nIndex++)
        {
            NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, nIndex);

            if (pNotification->pActions->len > 0)
            {
                *pnNotificationId = pNotification->nId;
                bFound = TRUE;

                break;
            }
        }

        g_ptr_array_unref (pNotifications);

        if (bFound)
        {
            return TRUE;
        }

        runLoopFor (10);
        nCurrentTime = g_get_monotonic_time ();
    }

    return FALSE;
}


static void testWarningDismissalSetsLimit (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    Options *pOptions = NULL;
    VolumeWarningMock *pWarning = warningMockNew (&pOptions);
    activateWarning (pOptions, pWarning);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    g_assert_true (volumeWarningGetActive (VOLUME_WARNING (pWarning)));

    notificationsMockCloseNotification (pFixture->pNotifications, nNotificationId, 2);
    runLoopFor (50);

    g_assert_false (volumeWarningGetActive (VOLUME_WARNING (pWarning)));
    g_assert_true (volumeWarningGetLimited (VOLUME_WARNING (pWarning)));
    g_assert_false (volumeWarningMockIsApproved (pWarning));

    warningMockFree (&pOptions, &pWarning);
}

static void testWarningCancelSetsLimit (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    Options *pOptions = NULL;
    VolumeWarningMock *pWarning = warningMockNew (&pOptions);
    activateWarning (pOptions, pWarning);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    notificationsMockInvokeAction (pFixture->pNotifications, nNotificationId, "cancel");
    runLoopFor (50);

    g_assert_false (volumeWarningGetActive (VOLUME_WARNING (pWarning)));
    g_assert_true (volumeWarningGetLimited (VOLUME_WARNING (pWarning)));
    g_assert_false (volumeWarningMockIsApproved (pWarning));

    warningMockFree (&pOptions, &pWarning);
}

static void testWarningAcknowledgementApprovesHighVolume (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    Options *pOptions = NULL;
    VolumeWarningMock *pWarning = warningMockNew (&pOptions);
    activateWarning (pOptions, pWarning);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    notificationsMockInvokeAction (pFixture->pNotifications, nNotificationId, "ok");
    notificationsMockCloseNotification (pFixture->pNotifications, nNotificationId, 2);
    runLoopFor (50);

    g_assert_false (volumeWarningGetActive (VOLUME_WARNING (pWarning)));
    g_assert_false (volumeWarningGetLimited (VOLUME_WARNING (pWarning)));
    g_assert_true (volumeWarningMockIsApproved (pWarning));

    warningMockFree (&pOptions, &pWarning);
}

static void testWarningApprovalPersists (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    Options *pOptions = options_new ();
    optionsSetWarningVolumeApprovedUntil (pOptions, 0);
    VolumeWarningMock *pWarningMock = volumeWarningMock_new (pOptions);

    volumeWarningMockSetApproved (pWarningMock, TRUE);
    gboolean bApproved = volumeWarningMockIsApproved (pWarningMock);
    g_assert_true (bApproved);

    gint64 nExpiresAt = optionsGetWarningVolumeApprovedUntil (pOptions);
    gint64 nNow = g_get_real_time ();
    g_assert_cmpint (nExpiresAt, >, nNow);
    g_assert_cmpint (nExpiresAt, <=, nNow + (G_GINT64_CONSTANT (20) * 60 * 60 * G_USEC_PER_SEC));

    g_clear_object (&pWarningMock);
    g_clear_object (&pOptions);

    pOptions = options_new ();
    nExpiresAt = optionsGetWarningVolumeApprovedUntil (pOptions);
    pWarningMock = volumeWarningMock_new (pOptions);
    bApproved = volumeWarningMockIsApproved (pWarningMock);
    g_assert_true (bApproved);
    g_assert_cmpint (optionsGetWarningVolumeApprovedUntil (pOptions), ==, nExpiresAt);

    volumeWarningMockSetApproved (pWarningMock, FALSE);
    nExpiresAt = optionsGetWarningVolumeApprovedUntil (pOptions);
    g_assert_cmpint (nExpiresAt, ==, 0);

    g_clear_object (&pWarningMock);
    g_clear_object (&pOptions);

    pOptions = options_new ();
    gint64 nExpiredAt = g_get_real_time () - G_USEC_PER_SEC;
    optionsSetWarningVolumeApprovedUntil (pOptions, nExpiredAt);
    pWarningMock = volumeWarningMock_new (pOptions);
    bApproved = volumeWarningMockIsApproved (pWarningMock);
    g_assert_false (bApproved);
    g_assert_cmpint (optionsGetWarningVolumeApprovedUntil (pOptions), ==, 0);

    g_clear_object (&pWarningMock);
    g_clear_object (&pOptions);
}

typedef struct
{
    gboolean bHeadphonesActive;
    gboolean bExpected;
} HeadphonesCase;

typedef struct
{
    gboolean bExpected;
    pa_volume_t nVolume;
    pa_volume_t nLoudVolume;
} VolumeCase;

typedef struct
{
    gboolean bApproved;
    gboolean bExpected;
} ApprovedCase;

typedef struct
{
    gboolean bEnabled;
    gboolean bExpected;
} WarningEnabledCase;

typedef struct
{
    gboolean bActive;
    gboolean bExpected;
} MultimediaActiveCase;

static void testTriggerConditions (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    static const HeadphonesCase lHeadphones[] =
    {
        {FALSE, FALSE},
        {TRUE, TRUE}
    };

    static const VolumeCase lVolumes[] =
    {
        {FALSE, 50, 100},
        {FALSE, 99, 100},
        {FALSE, 100, 100},
        {TRUE, 101, 100}
    };

    static const ApprovedCase lApproved[] =
    {
        {FALSE, TRUE},
        {TRUE, FALSE}
    };

    static const WarningEnabledCase lWarningsEnabled[] =
    {
        {TRUE, TRUE},
        {FALSE, FALSE}
    };

    static const MultimediaActiveCase lMultimediaActive[] =
    {
        {TRUE, TRUE},
        {FALSE, FALSE}
    };

    for (guint nHeadphones = 0; nHeadphones < G_N_ELEMENTS (lHeadphones); nHeadphones++)
    {
        for (guint nVolume = 0; nVolume < G_N_ELEMENTS (lVolumes); nVolume++)
        {
            for (guint nApproved = 0; nApproved < G_N_ELEMENTS (lApproved); nApproved++)
            {
                for (guint nWarnings = 0; nWarnings < G_N_ELEMENTS (lWarningsEnabled); nWarnings++)
                {
                    for (guint nMultimedia = 0; nMultimedia < G_N_ELEMENTS (lMultimediaActive); nMultimedia++)
                    {
                        notificationsMockClearNotifications (pFixture->pNotifications);
                        Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
                        VolumeWarningMock *pWarning = volumeWarningMock_new (pOptions);
                        gboolean bExpected = lHeadphones[nHeadphones].bExpected && lVolumes[nVolume].bExpected && lApproved[nApproved].bExpected && lWarningsEnabled[nWarnings].bExpected && lMultimediaActive[nMultimedia].bExpected;

                        optionsSetLoudVolume (pOptions, lVolumes[nVolume].nLoudVolume);
                        optionsSetLoudWarningEnabled (pOptions, lWarningsEnabled[nWarnings].bEnabled);
                        volumeWarningMockSetApproved (pWarning, lApproved[nApproved].bApproved);
                        volumeWarningMockSetOutputVolume (pWarning, lVolumes[nVolume].nVolume);
                        volumeWarningMockSetMultimediaActive (pWarning, lMultimediaActive[nMultimedia].bActive);
                        volumeWarningSetHeadphonesActive (VOLUME_WARNING (pWarning), lHeadphones[nHeadphones].bHeadphonesActive);

                        gboolean bWarningActive = volumeWarningGetActive (VOLUME_WARNING (pWarning));
                        g_assert_cmpint (bWarningActive, ==, bExpected);
                        GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);

                        if (bExpected)
                        {
                            g_assert_cmpuint (pNotifications->len, ==, 1);
                            NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, 0);
                            g_assert_cmpuint (pNotification->pActions->len, >, 0);
                        }
                        else
                        {
                            g_assert_cmpuint (pNotifications->len, ==, 0);
                        }

                        g_ptr_array_unref (pNotifications);
                        g_object_unref (pWarning);
                        g_object_unref (pOptions);
                    }
                }
            }
        }
    }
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

    g_test_add ("/volume-warning/dismissal-sets-limit", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningDismissalSetsLimit, notificationsFixtureTeardown);
    g_test_add ("/volume-warning/cancel-sets-limit", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningCancelSetsLimit, notificationsFixtureTeardown);
    g_test_add ("/volume-warning/acknowledgement-approves", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningAcknowledgementApprovesHighVolume, notificationsFixtureTeardown);
    g_test_add ("/volume-warning/approval-persists", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningApprovalPersists, notificationsFixtureTeardown);
    g_test_add ("/volume-warning/trigger-conditions", NotificationsFixture, NULL, notificationsFixtureSetup, testTriggerConditions, notificationsFixtureTeardown);

    gint nResult = g_test_run ();

    if (m_pSession != NULL)
    {
        g_dbus_connection_close_sync (m_pSession, NULL, NULL);
        g_clear_object (&m_pSession);
    }

    g_clear_pointer (&m_pTestBus, testDbusFree);

    return nResult;
}
