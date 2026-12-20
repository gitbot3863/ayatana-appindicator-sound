#include <gio/gio.h>
#include <libnotify/notify.h>
#include "indicator.h"
#include "media-player.h"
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

static void onObjectFinalized (gpointer pUserData, GObject *pObject G_GNUC_UNUSED)
{
    gboolean *pbFinalized = pUserData;
    *pbFinalized = TRUE;
}

static void waitForObjectFinalized (gboolean *pbFinalized)
{
    gint64 nDeadline = g_get_monotonic_time () + (2 * G_USEC_PER_SEC);

    while (!*pbFinalized && g_get_monotonic_time () < nDeadline)
    {
        runLoopFor (10);
    }

    g_assert_true (*pbFinalized);
    runLoopFor (50);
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

static void activateWarningForOutput (TestObjects *pObjects, VolumeControlActiveOutput eOutput)
{
    optionsSetLoudVolume (pObjects->pOptions, PA_VOLUME_NORM / 2);
    setMockVolume (pObjects, 0.90, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    volumeWarningMockSetOutputVolume (VOLUME_WARNING_MOCK (pObjects->pVolumeWarning), PA_VOLUME_NORM);
    volumeWarningMockSetMultimediaActive (VOLUME_WARNING_MOCK (pObjects->pVolumeWarning), TRUE);
    volumeControlMockSetActiveOutput (VOLUME_CONTROL_MOCK (pObjects->pVolumeControl), eOutput);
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

            if (!pNotification->bClosed && pNotification->pActions->len > 0)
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

static void assertMenuActionsAreNamespaced (GMenuModel *pMenu)
{
    static const gchar *lActionAttributes[] = {"action", "x-ayatana-sync-action"};
    gint nItems = g_menu_model_get_n_items (pMenu);

    for (gint nItem = 0; nItem < nItems; nItem++)
    {
        for (guint nAttribute = 0; nAttribute < G_N_ELEMENTS (lActionAttributes); nAttribute++)
        {
            gchar *sAction = NULL;
            gboolean bHasAction = g_menu_model_get_item_attribute (pMenu, nItem, lActionAttributes[nAttribute], "s", &sAction);

            if (bHasAction)
            {
                gboolean bNamespaced = g_str_has_prefix (sAction, "indicator.");
                g_assert_true (bNamespaced);
                g_free (sAction);
            }
        }

        GMenuModel *pSection = g_menu_model_get_item_link (pMenu, nItem, G_MENU_LINK_SECTION);

        if (pSection != NULL)
        {
            assertMenuActionsAreNamespaced (pSection);
            g_object_unref (pSection);
        }

        GMenuModel *pSubmenu = g_menu_model_get_item_link (pMenu, nItem, G_MENU_LINK_SUBMENU);

        if (pSubmenu != NULL)
        {
            assertMenuActionsAreNamespaced (pSubmenu);
            g_object_unref (pSubmenu);
        }
    }
}

static void testServiceMenuStructure (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    GMenuModel *pMenu = indicatorSoundGetMenu (cObjects.pIndicator);
    g_assert_nonnull (pMenu);
    assertMenuActionsAreNamespaced (pMenu);
    gint nItemCount = g_menu_model_get_n_items (pMenu);
    g_assert_cmpint (nItemCount, ==, 2);

    GMenuModel *pVolumeSection = g_menu_model_get_item_link (pMenu, 0, G_MENU_LINK_SECTION);
    g_assert_nonnull (pVolumeSection);
    nItemCount = g_menu_model_get_n_items (pVolumeSection);
    g_assert_cmpint (nItemCount, ==, 2);

    GVariant *pType = g_menu_model_get_item_attribute_value (pVolumeSection, 1, "x-ayatana-type", G_VARIANT_TYPE_STRING);
    g_assert_nonnull (pType);
    const gchar *sType = g_variant_get_string (pType, NULL);
    g_assert_cmpstr (sType, ==, "org.ayatana.indicator.slider");

    g_variant_unref (pType);
    g_object_unref (pVolumeSection);

    GMenuModel *pSettingsSection = g_menu_model_get_item_link (pMenu, 1, G_MENU_LINK_SECTION);
    g_assert_nonnull (pSettingsSection);
    nItemCount = g_menu_model_get_n_items (pSettingsSection);
    g_assert_cmpint (nItemCount, ==, 1);
    gchar *sAction = NULL;
    gboolean bHasAction = g_menu_model_get_item_attribute (pSettingsSection, 0, "action", "s", &sAction);
    g_assert_true (bHasAction);
    g_assert_cmpstr (sAction, ==, "indicator.desktop-settings");
    g_free (sAction);
    g_object_unref (pSettingsSection);
    testObjectsClear (&cObjects);
}

static guint countPlayerSections (GMenuModel *pMenu)
{
    guint nCount = 0;
    gint nItems = g_menu_model_get_n_items (pMenu);

    for (gint nIndex = 0; nIndex < nItems; nIndex++)
    {
        GMenuModel *pSection = g_menu_model_get_item_link (pMenu, nIndex, G_MENU_LINK_SECTION);

        if (pSection != NULL)
        {
            gchar *sAction = NULL;
            gboolean bHasAction = g_menu_model_get_item_attribute (pSection, 0, "action", "s", &sAction);
            gboolean bIsPlayerAction = bHasAction && g_str_has_prefix (sAction, "indicator.player-");

            if (bIsPlayerAction)
            {
                nCount++;
            }

            g_free (sAction);
            g_object_unref (pSection);
        }
    }

    return nCount;
}

static GMenuModel* getPlayerSection (GMenuModel *pMenu, const gchar *sExpectedAction)
{
    gint nItems = g_menu_model_get_n_items (pMenu);

    for (gint nIndex = 0; nIndex < nItems; nIndex++)
    {
        GMenuModel *pSection = g_menu_model_get_item_link (pMenu, nIndex, G_MENU_LINK_SECTION);

        if (pSection != NULL)
        {
            gchar *sAction = NULL;
            gboolean bHasAction = g_menu_model_get_item_attribute (pSection, 0, "action", "s", &sAction);
            gboolean bMatches = bHasAction && g_strcmp0 (sAction, sExpectedAction) == 0;
            g_free (sAction);

            if (bMatches)
            {
                return pSection;
            }

            g_object_unref (pSection);
        }
    }

    return NULL;
}

static void testServiceShowsAllRunningPlayers (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    MediaPlayer *pFirst = g_object_new (MEDIA_PLAYER_TYPE, NULL);
    mediaPlayerSetIdentity (pFirst, "player-one", "Player One", NULL);
    MediaPlayer *pSecond = g_object_new (MEDIA_PLAYER_TYPE, NULL);
    mediaPlayerSetIdentity (pSecond, "player-two", "Player Two", NULL);
    mediaPlayerSetRunning (pFirst, TRUE, ":1.10");
    mediaPlayerSetRunning (pSecond, TRUE, ":1.11");
    mediaPlayerSetState (pFirst, "Paused");
    mediaPlayerSetState (pSecond, "Playing");
    mediaPlayerSetCapabilities (pFirst, TRUE, TRUE, TRUE);
    mediaPlayerSetCapabilities (pSecond, TRUE, TRUE, TRUE);
    MediaPlayerList *pPlayers = g_object_new (MEDIA_PLAYER_LIST_TYPE, NULL);
    mediaPlayerListAdd (pPlayers, pFirst);
    mediaPlayerListAdd (pPlayers, pSecond);

    TestObjects cObjects = {0};
    cObjects.pOptions = g_object_new (OPTIONS_TYPE, NULL);
    VolumeControlMock *pVolumeControlMock = volumeControlMock_new (cObjects.pOptions);
    VolumeWarningMock *pVolumeWarningMock = volumeWarningMock_new (cObjects.pOptions);
    cObjects.pVolumeControl = VOLUME_CONTROL (pVolumeControlMock);
    cObjects.pVolumeWarning = VOLUME_WARNING (pVolumeWarningMock);
    cObjects.pIndicator = indicatorSound_new ();
    indicatorSoundSetDependencies (cObjects.pIndicator, pPlayers, cObjects.pVolumeControl, cObjects.pOptions, cObjects.pVolumeWarning);

    GMenuModel *pMenu = indicatorSoundGetMenu (cObjects.pIndicator);
    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    assertMenuActionsAreNamespaced (pMenu);
    guint nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 2);

    GMenuModel *pPlayerSection = getPlayerSection (pMenu, "indicator.player-one");
    g_assert_nonnull (pPlayerSection);
    GVariant *pValue = g_menu_model_get_item_attribute_value (pPlayerSection, 1, "x-ayatana-play-action", G_VARIANT_TYPE_STRING);
    g_assert_nonnull (pValue);
    const gchar *sValue = g_variant_get_string (pValue, NULL);
    g_assert_cmpstr (sValue, ==, "play.player-one");
    g_variant_unref (pValue);
    g_object_unref (pPlayerSection);

    pPlayerSection = getPlayerSection (pMenu, "indicator.player-two");
    g_assert_nonnull (pPlayerSection);
    pValue = g_menu_model_get_item_attribute_value (pPlayerSection, 1, "x-ayatana-play-action", G_VARIANT_TYPE_STRING);
    g_assert_nonnull (pValue);
    sValue = g_variant_get_string (pValue, NULL);
    g_assert_cmpstr (sValue, ==, "play.player-two");
    g_variant_unref (pValue);
    pValue = g_menu_model_get_item_attribute_value (pPlayerSection, 1, "x-ayatana-next-action", G_VARIANT_TYPE_STRING);
    g_assert_nonnull (pValue);
    sValue = g_variant_get_string (pValue, NULL);
    g_assert_cmpstr (sValue, ==, "next.player-two");
    g_variant_unref (pValue);
    pValue = g_menu_model_get_item_attribute_value (pPlayerSection, 1, "x-ayatana-previous-action", G_VARIANT_TYPE_STRING);
    g_assert_nonnull (pValue);
    sValue = g_variant_get_string (pValue, NULL);
    g_assert_cmpstr (sValue, ==, "previous.player-two");
    g_variant_unref (pValue);
    g_object_unref (pPlayerSection);

    gboolean bActionEnabled = g_action_group_get_action_enabled (pActions, "play.player-two");
    g_assert_true (bActionEnabled);
    bActionEnabled = g_action_group_get_action_enabled (pActions, "next.player-two");
    g_assert_true (bActionEnabled);
    bActionEnabled = g_action_group_get_action_enabled (pActions, "previous.player-two");
    g_assert_true (bActionEnabled);

    GVariant *pState = g_action_group_get_action_state (pActions, "play.player-two");
    g_assert_nonnull (pState);
    gboolean bStateHasStringType = g_variant_is_of_type (pState, G_VARIANT_TYPE_STRING);
    g_assert_true (bStateHasStringType);
    sValue = g_variant_get_string (pState, NULL);
    g_assert_cmpstr (sValue, ==, "Playing");
    g_variant_unref (pState);

    mediaPlayerSetState (pSecond, "Paused");
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 2);
    pState = g_action_group_get_action_state (pActions, "play.player-two");
    g_assert_nonnull (pState);
    bStateHasStringType = g_variant_is_of_type (pState, G_VARIANT_TYPE_STRING);
    g_assert_true (bStateHasStringType);
    sValue = g_variant_get_string (pState, NULL);
    g_assert_cmpstr (sValue, ==, "Paused");
    g_variant_unref (pState);

    mediaPlayerSetState (pFirst, "Playing");
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 2);

    mediaPlayerSetRunning (pFirst, FALSE, NULL);
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 1);
    pPlayerSection = getPlayerSection (pMenu, "indicator.player-one");
    g_assert_null (pPlayerSection);

    mediaPlayerSetRunning (pSecond, FALSE, NULL);
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 0);

    mediaPlayerSetRunning (pFirst, TRUE, ":1.10");
    mediaPlayerSetState (pFirst, "Playing");
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 1);
    mediaPlayerSetState (pFirst, "Stopped");
    nPlayerSectionCount = countPlayerSections (pMenu);
    g_assert_cmpuint (nPlayerSectionCount, ==, 0);

    mediaPlayerListRemove (pPlayers, pFirst);
    pState = g_action_group_get_action_state (pActions, "play.player-one");
    g_assert_null (pState);

    testObjectsClear (&cObjects);
    g_object_unref (pSecond);
    g_object_unref (pFirst);
    g_object_unref (pPlayers);
}
static void testBasicObject (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    g_assert_nonnull (cObjects.pIndicator);
    runLoopFor (50);
    testObjectsClear (&cObjects);
}

static void testActiveOutputControlsWarningEligibility (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    static const struct
    {
        VolumeControlActiveOutput eOutput;
        gboolean bExpected;
    } lOutputs[] =
    {
        {VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS, FALSE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES, TRUE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES, TRUE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_SPEAKER, FALSE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_USB_SPEAKER, FALSE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES, TRUE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_SPEAKER, FALSE},
        {VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES, TRUE}
    };

    for (guint nIndex = 0; nIndex < G_N_ELEMENTS (lOutputs); nIndex++)
    {
        TestObjects cObjects = {0};
        testObjectsInit (&cObjects);
        activateWarningForOutput (&cObjects, lOutputs[nIndex].eOutput);
        gboolean bWarningActive = volumeWarningGetActive (cObjects.pVolumeWarning);
        g_assert_cmpint (bWarningActive, ==, lOutputs[nIndex].bExpected);
        testObjectsClear (&cObjects);
    }
}

static void testWarningDoesNotAddIndicatorAction (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    activateWarningForOutput (&cObjects, VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);
    g_assert_true (volumeWarningGetActive (cObjects.pVolumeWarning));

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    gboolean bHasAction = g_action_group_has_action (pActions, "high-volume");
    g_assert_false (bHasAction);
    GMenuModel *pMenu = indicatorSoundGetMenu (cObjects.pIndicator);
    gint nItemCount = g_menu_model_get_n_items (pMenu);
    g_assert_cmpint (nItemCount, ==, 2);

    testObjectsClear (&cObjects);
}

static void testWarningClosesVolumeNotification (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    activateWarningForOutput (&cObjects, VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);

    guint nWarningId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nWarningId);
    g_assert_true (bFoundWarning);

    GPtrArray *pNotifications = notificationsMockGetNotifications (pFixture->pNotifications);
    gboolean bFoundClosedInfo = FALSE;
    gboolean bFoundVisibleWarning = FALSE;

    for (guint nIndex = 0; nIndex < pNotifications->len; nIndex++)
    {
        NotificationMockEntry *pNotification = g_ptr_array_index (pNotifications, nIndex);

        if (pNotification->pActions->len == 0 && pNotification->bClosed)
        {
            bFoundClosedInfo = TRUE;
        }
        else if (pNotification->nId == nWarningId && pNotification->pActions->len > 0 && !pNotification->bClosed)
        {
            bFoundVisibleWarning = TRUE;
        }
    }

    g_assert_true (bFoundClosedInfo);
    g_assert_true (bFoundVisibleWarning);

    g_ptr_array_unref (pNotifications);
    testObjectsClear (&cObjects);
}

static void testSliderWarningPreventsSuddenVolumeIncrease (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    optionsSetLoudVolume (cObjects.pOptions, PA_VOLUME_NORM / 2);
    setMockVolume (&cObjects, 0.30, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    volumeWarningMockSetOutputVolume (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning), PA_VOLUME_NORM * 3 / 10);
    volumeWarningMockSetMultimediaActive (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning), TRUE);
    volumeControlMockSetActiveOutput (VOLUME_CONTROL_MOCK (cObjects.pVolumeControl), VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pVolumeValue = g_variant_ref_sink (g_variant_new_double (0.90));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);

    g_assert_true (volumeWarningGetActive (cObjects.pVolumeWarning));
    VolumeControlVolume *pVolume = volumeControlGetVolume (cObjects.pVolumeControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.30, 0.0001);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);

    pVolumeValue = g_variant_ref_sink (g_variant_new_double (1.0));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.30, 0.0001);

    testObjectsClear (&cObjects);
}

static void testDismissedWarningLimitsVolume (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    activateWarningForOutput (&cObjects, VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    VolumeControlVolume *pVolume = volumeControlGetVolume (cObjects.pVolumeControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.90, 0.0001);

    notificationsMockCloseNotification (pFixture->pNotifications, nNotificationId, 2);
    runLoopFor (50);
    g_assert_false (volumeWarningGetActive (cObjects.pVolumeWarning));
    g_assert_true (volumeWarningGetLimited (cObjects.pVolumeWarning));
    g_assert_false (volumeWarningMockIsApproved (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning)));
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.50, 0.0001);

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pVolumeValue = g_variant_ref_sink (g_variant_new_double (1.0));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.50, 0.0001);

    VolumeControlVolume cExternalVolume = {1.0, VOLUME_CONTROL_VOLUME_REASONS_ACCOUNTS_SERVICE_SET};
    volumeControlSetVolume (cObjects.pVolumeControl, &cExternalVolume);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.50, 0.0001);

    volumeControlMockSetActiveOutput (VOLUME_CONTROL_MOCK (cObjects.pVolumeControl), VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS);
    g_assert_true (volumeWarningGetLimited (cObjects.pVolumeWarning));
    volumeControlMockSetActiveOutput (VOLUME_CONTROL_MOCK (cObjects.pVolumeControl), VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);
    g_assert_true (volumeWarningGetLimited (cObjects.pVolumeWarning));

    volumeWarningMockSetMultimediaActive (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning), FALSE);
    g_assert_false (volumeWarningGetLimited (cObjects.pVolumeWarning));
    pVolumeValue = g_variant_ref_sink (g_variant_new_double (1.0));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 1.0, 0.0001);

    testObjectsClear (&cObjects);
}

static void testCancelledWarningLimitsVolume (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    activateWarningForOutput (&cObjects, VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    notificationsMockInvokeAction (pFixture->pNotifications, nNotificationId, "cancel");
    runLoopFor (50);

    g_assert_false (volumeWarningGetActive (cObjects.pVolumeWarning));
    g_assert_true (volumeWarningGetLimited (cObjects.pVolumeWarning));
    g_assert_false (volumeWarningMockIsApproved (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning)));

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pVolumeValue = g_variant_ref_sink (g_variant_new_double (1.0));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);

    VolumeControlVolume *pVolume = volumeControlGetVolume (cObjects.pVolumeControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.50, 0.0001);

    testObjectsClear (&cObjects);
}

static void testAmplifiedVolumePresentation (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    optionsSetMaxVolume (cObjects.pOptions, 2.0);
    cObjects.pIndicator->pPrivate->pIndicator = app_indicator_new ("indicator-test-amplified-volume", "audio-volume-muted-panel", APP_INDICATOR_CATEGORY_HARDWARE);

    setMockVolume (&cObjects, 1.5, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pSliderState = g_action_group_get_action_state (pActions, "volume");
    g_assert_nonnull (pSliderState);
    g_assert_cmpfloat_with_epsilon (g_variant_get_double (pSliderState), 0.75, 0.0001);
    g_variant_unref (pSliderState);

    gchar *sIconName = NULL;
    gchar *sIconDescription = NULL;
    g_object_get (cObjects.pIndicator->pPrivate->pIndicator, "icon-name", &sIconName, "icon-desc", &sIconDescription, NULL);
    g_assert_cmpstr (sIconName, ==, "audio-volume-high-panel");
    g_assert_cmpstr (sIconDescription, ==, "Volume (75%)");
    g_free (sIconName);
    g_free (sIconDescription);

    optionsSetMaxVolume (cObjects.pOptions, 3.0);
    pSliderState = g_action_group_get_action_state (pActions, "volume");
    g_assert_nonnull (pSliderState);
    g_assert_cmpfloat_with_epsilon (g_variant_get_double (pSliderState), 0.50, 0.0001);
    g_variant_unref (pSliderState);

    g_object_get (cObjects.pIndicator->pPrivate->pIndicator, "icon-name", &sIconName, "icon-desc", &sIconDescription, NULL);
    g_assert_cmpstr (sIconName, ==, "audio-volume-high-panel");
    g_assert_cmpstr (sIconDescription, ==, "Volume (50%)");
    g_free (sIconName);
    g_free (sIconDescription);

    AppIndicator *pAppIndicator = cObjects.pIndicator->pPrivate->pIndicator;
    gboolean bAppIndicatorFinalized = FALSE;
    g_object_weak_ref (G_OBJECT (pAppIndicator), onObjectFinalized, &bAppIndicatorFinalized);
    testObjectsClear (&cObjects);
    waitForObjectFinalized (&bAppIndicatorFinalized);
}

static void testAmplifiedVolumeSliderUsesConfiguredMaximum (NotificationsFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    optionsSetMaxVolume (cObjects.pOptions, 2.0);

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pVolumeValue = g_variant_ref_sink (g_variant_new_double (0.75));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);

    VolumeControlVolume *pVolume = volumeControlGetVolume (cObjects.pVolumeControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 1.5, 0.0001);

    GVariant *pSliderState = g_action_group_get_action_state (pActions, "volume");
    g_assert_nonnull (pSliderState);
    g_assert_cmpfloat_with_epsilon (g_variant_get_double (pSliderState), 0.75, 0.0001);
    g_variant_unref (pSliderState);

    testObjectsClear (&cObjects);
}

static void testApprovedWarningAllowsVolumeIncrease (NotificationsFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    TestObjects cObjects = {0};
    testObjectsInit (&cObjects);
    activateWarningForOutput (&cObjects, VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES);

    guint nNotificationId = 0;
    gboolean bFoundWarning = waitForWarningNotification (pFixture, &nNotificationId);
    g_assert_true (bFoundWarning);
    notificationsMockInvokeAction (pFixture->pNotifications, nNotificationId, "ok");
    notificationsMockCloseNotification (pFixture->pNotifications, nNotificationId, 2);
    runLoopFor (50);

    g_assert_false (volumeWarningGetActive (cObjects.pVolumeWarning));
    g_assert_false (volumeWarningGetLimited (cObjects.pVolumeWarning));
    g_assert_true (volumeWarningMockIsApproved (VOLUME_WARNING_MOCK (cObjects.pVolumeWarning)));
    VolumeControlVolume *pVolume = volumeControlGetVolume (cObjects.pVolumeControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 0.90, 0.0001);

    GActionGroup *pActions = indicatorSoundGetActions (cObjects.pIndicator);
    GVariant *pVolumeValue = g_variant_ref_sink (g_variant_new_double (1.0));
    g_action_group_change_action_state (pActions, "volume", pVolumeValue);
    g_variant_unref (pVolumeValue);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 1.0, 0.0001);

    testObjectsClear (&cObjects);
}

int main (int nArgc, char **pArgv)
{
    g_test_init (&nArgc, &pArgv, NULL);

    m_pTestBus = testDbusNew ();
    GError *pError = NULL;
    m_pSession = testDbusConnect (m_pTestBus, G_BUS_TYPE_SESSION, &pError);
    g_assert_no_error (pError);
    g_assert_nonnull (m_pSession);

    g_test_add ("/indicator/menu/desktop-structure", NotificationsFixture, NULL, notificationsFixtureSetup, testServiceMenuStructure, notificationsFixtureTeardown);
    g_test_add ("/indicator/menu/all-running-players", NotificationsFixture, NULL, notificationsFixtureSetup, testServiceShowsAllRunningPlayers, notificationsFixtureTeardown);
    g_test_add ("/indicator/basic-object", NotificationsFixture, NULL, notificationsFixtureSetup, testBasicObject, notificationsFixtureTeardown);
    g_test_add ("/indicator/output-controls-warning-eligibility", NotificationsFixture, NULL, notificationsFixtureSetup, testActiveOutputControlsWarningEligibility, notificationsFixtureTeardown);
    g_test_add ("/indicator/warning-does-not-add-action", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningDoesNotAddIndicatorAction, notificationsFixtureTeardown);
    g_test_add ("/indicator/warning-closes-volume-notification", NotificationsFixture, NULL, notificationsFixtureSetup, testWarningClosesVolumeNotification, notificationsFixtureTeardown);
    g_test_add ("/indicator/slider-warning-prevents-sudden-volume-increase", NotificationsFixture, NULL, notificationsFixtureSetup, testSliderWarningPreventsSuddenVolumeIncrease, notificationsFixtureTeardown);
    g_test_add ("/indicator/dismissed-warning-limits-volume", NotificationsFixture, NULL, notificationsFixtureSetup, testDismissedWarningLimitsVolume, notificationsFixtureTeardown);
    g_test_add ("/indicator/cancelled-warning-limits-volume", NotificationsFixture, NULL, notificationsFixtureSetup, testCancelledWarningLimitsVolume, notificationsFixtureTeardown);
    g_test_add ("/indicator/approved-warning-allows-volume-increase", NotificationsFixture, NULL, notificationsFixtureSetup, testApprovedWarningAllowsVolumeIncrease, notificationsFixtureTeardown);
    g_test_add ("/indicator/amplified-volume-presentation", NotificationsFixture, NULL, notificationsFixtureSetup, testAmplifiedVolumePresentation, notificationsFixtureTeardown);
    g_test_add ("/indicator/amplified-volume-slider-uses-configured-maximum", NotificationsFixture, NULL, notificationsFixtureSetup, testAmplifiedVolumeSliderUsesConfiguredMaximum, notificationsFixtureTeardown);

    gint nResult = g_test_run ();

    if (m_pSession != NULL)
    {
        g_dbus_connection_close_sync (m_pSession, NULL, NULL);
        g_clear_object (&m_pSession);
    }

    g_clear_pointer (&m_pTestBus, testDbusFree);

    return nResult;
}
