#include "volume-control-pulse.h"
#include "pulseaudio-mock.h"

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

static void testConnectsToPulseAudio (void)
{
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
    pa_glib_mainloop *pMainloop = pa_glib_mainloop_new (NULL);
    VolumeControl *pControl = volumeControlPulse_new (pOptions, pMainloop, NULL);

    g_assert_nonnull (pControl);

    gboolean bReady = FALSE;
    g_object_get (pControl, "ready", &bReady, NULL);
    g_assert_false (bReady);

    g_main_context_iteration (NULL, FALSE);
    g_object_get (pControl, "ready", &bReady, NULL);
    g_assert_false (bReady);

    runLoopFor (100);
    g_object_get (pControl, "ready", &bReady, NULL);
    g_assert_true (bReady);

    g_clear_object (&pControl);
    runLoopFor (10);
    g_clear_object (&pOptions);
    g_clear_pointer (&pMainloop, pa_glib_mainloop_free);
}

static void testDetectsBluetoothHeadphones (void)
{
    pulseaudioMockSetDefaultSinkBluetoothHeadphones (TRUE);
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
    pa_glib_mainloop *pMainloop = pa_glib_mainloop_new (NULL);
    VolumeControl *pControl = volumeControlPulse_new (pOptions, pMainloop, NULL);

    runLoopFor (100);

    VolumeControlActiveOutput eOutput = volumeControlGetActiveOutput (pControl);
    g_assert_cmpint (eOutput, ==, VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES);

    g_clear_object (&pControl);
    runLoopFor (10);
    g_clear_object (&pOptions);
    g_clear_pointer (&pMainloop, pa_glib_mainloop_free);
    pulseaudioMockSetDefaultSinkBluetoothHeadphones (FALSE);
}

static void testWaitsForDefaultSink (void)
{
    pulseaudioMockSetDefaultSinkAvailable (FALSE);
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
    pa_glib_mainloop *pMainloop = pa_glib_mainloop_new (NULL);
    VolumeControl *pControl = volumeControlPulse_new (pOptions, pMainloop, NULL);

    runLoopFor (100);
    gboolean bReady = FALSE;
    g_object_get (pControl, "ready", &bReady, NULL);
    g_assert_false (bReady);

    pulseaudioMockSetDefaultSinkAvailable (TRUE);
    gboolean bEmitted = pulseaudioMockEmitServerChanged ();
    g_assert_true (bEmitted);
    runLoopFor (100);
    g_object_get (pControl, "ready", &bReady, NULL);
    g_assert_true (bReady);

    g_clear_object (&pControl);
    runLoopFor (10);
    g_clear_object (&pOptions);
    g_clear_pointer (&pMainloop, pa_glib_mainloop_free);
    pulseaudioMockSetDefaultSinkAvailable (TRUE);
}

static void testStoresVolumeAndReason (void)
{
    VolumeControl *pControl = g_object_new (VOLUME_CONTROL_TYPE, NULL);
    VolumeControlVolume cVolume = {0.90, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS};
    volumeControlSetVolume (pControl, &cVolume);

    VolumeControlVolume *pCurrentVolume = volumeControlGetVolume (pControl);
    g_assert_cmpfloat_with_epsilon (pCurrentVolume->fVolume, 0.90, 0.0001);
    g_assert_cmpint (pCurrentVolume->eReason, ==, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);

    g_object_unref (pControl);
}

static void testAccountsServiceVolumeRange (void)
{
    AccountsServiceAccess *pAccountsService = g_object_new (ACCOUNTS_SERVICE_ACCESS_TYPE, NULL);
    GParamSpec *pSpec = g_object_class_find_property (G_OBJECT_GET_CLASS (pAccountsService), "volume");
    g_assert_nonnull (pSpec);
    g_assert_true (G_IS_PARAM_SPEC_DOUBLE (pSpec));
    g_assert_cmpfloat (G_PARAM_SPEC_DOUBLE (pSpec)->maximum, ==, 1.0);
    g_object_unref (pAccountsService);
}

static void testVolumeClampUsesMaximum (void)
{
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
    VolumeControl *pControl = g_object_new (VOLUME_CONTROL_TYPE, NULL);
    volumeControlSetOptions (pControl, pOptions);

    volumeControlSetVolumeClamp (pControl, 1.525, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    VolumeControlVolume *pVolume = volumeControlGetVolume (pControl);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 1.0, 0.0001);
    g_assert_cmpint (pVolume->eReason, ==, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);

    optionsSetMaxVolume (pOptions, 1.5);
    volumeControlSetVolumeClamp (pControl, 1.525, VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER);
    g_assert_cmpfloat_with_epsilon (pVolume->fVolume, 1.5, 0.0001);
    g_assert_cmpint (pVolume->eReason, ==, VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER);

    volumeControlSetVolumeClamp (pControl, -0.25, VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE);
    g_assert_cmpfloat (pVolume->fVolume, ==, 0.0);

    g_object_unref (pControl);
    g_object_unref (pOptions);
}

int main (int nArgc, char **pArgv)
{
    g_test_init (&nArgc, &pArgv, NULL);
    g_test_add_func ("/volume-control/connects-to-pulse-audio", testConnectsToPulseAudio);
    g_test_add_func ("/volume-control/detects-bluetooth-headphones", testDetectsBluetoothHeadphones);
    g_test_add_func ("/volume-control/waits-for-default-sink", testWaitsForDefaultSink);
    g_test_add_func ("/volume-control/stores-volume-and-reason", testStoresVolumeAndReason);
    g_test_add_func ("/volume-control/clamps-volume-to-option", testVolumeClampUsesMaximum);
    g_test_add_func ("/volume-control/accounts-service-volume-range", testAccountsServiceVolumeRange);

    gint nResult = g_test_run ();

    return nResult;
}
