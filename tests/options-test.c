#include <gio/gio.h>
#include <pulse/pulseaudio.h>
#include "options.h"

static void testDefaultValues (void)
{
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);
    pa_volume_t nExpectedLoudVolume = pa_sw_volume_from_dB (-8.0);
    GParamSpec *pLoudVolumeSpec = g_object_class_find_property (G_OBJECT_GET_CLASS (pOptions), "loud-volume");
    g_assert_nonnull (pLoudVolumeSpec);
    guint nLoudVolumeDefault = G_PARAM_SPEC_UINT (pLoudVolumeSpec)->default_value;

    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 1.0);
    g_assert_cmpuint (optionsGetLoudVolume (pOptions), ==, nExpectedLoudVolume);
    g_assert_cmpuint (nLoudVolumeDefault, ==, nExpectedLoudVolume);
    g_assert_true (optionsGetLoudWarningEnabled (pOptions));

    g_object_unref (pOptions);
}

static void testMaxVolume (void)
{
    Options *pOptions = g_object_new (OPTIONS_TYPE, NULL);

    optionsSetMaxVolume (pOptions, 1.5);
    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 1.5);

    optionsSetMaxVolume (pOptions, 0.75);
    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 0.75);

    g_object_unref (pOptions);
}

static void iterateMainContext (void)
{
    gboolean bPending = g_main_context_iteration (NULL, FALSE);

    while (bPending)
    {
        bPending = g_main_context_iteration (NULL, FALSE);
    }
}

static void restoreEnvironmentVariable (const gchar *sVariable, gchar *sOriginalValue)
{
    if (sOriginalValue != NULL)
    {
        g_setenv (sVariable, sOriginalValue, TRUE);
    }
    else
    {
        g_unsetenv (sVariable);
    }

    g_free (sOriginalValue);
}

static void testDesktopAmplifiedVolume (const gchar *sDesktop, const gchar *sSchema, const gchar *sKey)
{
    gchar *sOriginalCurrentDesktop = g_strdup (g_getenv ("XDG_CURRENT_DESKTOP"));
    gchar *sOriginalSessionDesktop = g_strdup (g_getenv ("XDG_SESSION_DESKTOP"));
    gchar *sOriginalDesktopSession = g_strdup (g_getenv ("DESKTOP_SESSION"));
    g_setenv ("XDG_CURRENT_DESKTOP", sDesktop, TRUE);
    g_unsetenv ("XDG_SESSION_DESKTOP");
    g_unsetenv ("DESKTOP_SESSION");

    Options *pOptions = options_new ();
    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 1.0);

    GSettings *pDesktopSettings = g_settings_new (sSchema);
    gboolean bChanged = g_settings_set_boolean (pDesktopSettings, sKey, TRUE);
    g_assert_true (bChanged);
    g_settings_sync ();
    iterateMainContext ();

    gdouble fExpectedMaxVolume = (gdouble) PA_VOLUME_UI_MAX / (gdouble) PA_VOLUME_NORM;
    g_assert_cmpfloat_with_epsilon (optionsGetMaxVolume (pOptions), fExpectedMaxVolume, 0.0001);

    bChanged = g_settings_set_boolean (pDesktopSettings, sKey, FALSE);
    g_assert_true (bChanged);
    g_settings_sync ();
    iterateMainContext ();
    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 1.0);

    g_object_unref (pDesktopSettings);
    g_object_unref (pOptions);

    restoreEnvironmentVariable ("XDG_CURRENT_DESKTOP", sOriginalCurrentDesktop);
    restoreEnvironmentVariable ("XDG_SESSION_DESKTOP", sOriginalSessionDesktop);
    restoreEnvironmentVariable ("DESKTOP_SESSION", sOriginalDesktopSession);
}

static void testMateAmplifiedVolume (void)
{
    testDesktopAmplifiedVolume ("MATE", "org.mate.sound", "volume-overamplifiable");
}

static void testBudgieAmplifiedVolume (void)
{
    testDesktopAmplifiedVolume ("Budgie:GNOME", "com.solus-project.budgie-raven", "allow-volume-overdrive");
}

static void testUnknownDesktopVolumeMaximum (void)
{
    gchar *sOriginalCurrentDesktop = g_strdup (g_getenv ("XDG_CURRENT_DESKTOP"));
    gchar *sOriginalSessionDesktop = g_strdup (g_getenv ("XDG_SESSION_DESKTOP"));
    gchar *sOriginalDesktopSession = g_strdup (g_getenv ("DESKTOP_SESSION"));
    g_setenv ("XDG_CURRENT_DESKTOP", "ExampleDesktop", TRUE);
    g_unsetenv ("XDG_SESSION_DESKTOP");
    g_unsetenv ("DESKTOP_SESSION");

    Options *pOptions = options_new ();
    g_assert_cmpfloat (optionsGetMaxVolume (pOptions), ==, 1.0);
    g_object_unref (pOptions);

    restoreEnvironmentVariable ("XDG_CURRENT_DESKTOP", sOriginalCurrentDesktop);
    restoreEnvironmentVariable ("XDG_SESSION_DESKTOP", sOriginalSessionDesktop);
    restoreEnvironmentVariable ("DESKTOP_SESSION", sOriginalDesktopSession);
}

static void testWarningEnabledSetting (void)
{
    Options *pOptions = options_new ();
    GSettings *pSettings = g_settings_new ("org.ayatana.appindicator.sound");
    gboolean bChanged = g_settings_set_boolean (pSettings, "warning-volume-enabled", FALSE);
    g_assert_true (bChanged);
    g_settings_sync ();

    gboolean bPending = g_main_context_iteration (NULL, FALSE);

    while (bPending)
    {
        bPending = g_main_context_iteration (NULL, FALSE);
    }

    g_assert_false (optionsGetLoudWarningEnabled (pOptions));

    bChanged = g_settings_set_boolean (pSettings, "warning-volume-enabled", TRUE);
    g_assert_true (bChanged);
    g_settings_sync ();

    bPending = g_main_context_iteration (NULL, FALSE);

    while (bPending)
    {
        bPending = g_main_context_iteration (NULL, FALSE);
    }

    g_assert_true (optionsGetLoudWarningEnabled (pOptions));

    g_object_unref (pSettings);
    g_object_unref (pOptions);
}

static void testWarningApprovalExpiryPersists (void)
{
    Options *pOptions = options_new ();
    gint64 nExpiresAt = g_get_real_time () + (G_GINT64_CONSTANT (20) * 60 * 60 * G_USEC_PER_SEC);
    optionsSetWarningVolumeApprovedUntil (pOptions, nExpiresAt);
    g_assert_cmpint (optionsGetWarningVolumeApprovedUntil (pOptions), ==, nExpiresAt);
    g_object_unref (pOptions);

    pOptions = options_new ();
    g_assert_cmpint (optionsGetWarningVolumeApprovedUntil (pOptions), ==, nExpiresAt);
    optionsSetWarningVolumeApprovedUntil (pOptions, 0);
    g_assert_cmpint (optionsGetWarningVolumeApprovedUntil (pOptions), ==, 0);
    g_object_unref (pOptions);
}

int main (int nArgc, char **pArgv)
{
    g_setenv ("GSETTINGS_SCHEMA_DIR", SCHEMA_DIR, TRUE);
    g_setenv ("GSETTINGS_BACKEND", "memory", TRUE);
    g_test_init (&nArgc, &pArgv, NULL);

    g_test_add_func ("/options/default-values", testDefaultValues);
    g_test_add_func ("/options/max-volume", testMaxVolume);
    g_test_add_func ("/options/mate-amplified-volume", testMateAmplifiedVolume);
    g_test_add_func ("/options/budgie-amplified-volume", testBudgieAmplifiedVolume);
    g_test_add_func ("/options/unknown-desktop-volume-maximum", testUnknownDesktopVolumeMaximum);
    g_test_add_func ("/options/warning-enabled-setting", testWarningEnabledSetting);
    g_test_add_func ("/options/warning-approval-expiry-persists", testWarningApprovalExpiryPersists);

    gint nResult = g_test_run ();

    return nResult;
}
