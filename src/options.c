#include <pulse/pulseaudio.h>
#include <ayatana/common/utils.h>
#include "options.h"

G_DEFINE_TYPE_WITH_PRIVATE (Options, options, G_TYPE_OBJECT)

enum
{
    OPTIONS_PROP_0,
    OPTIONS_PROP_MAX_VOLUME,
    OPTIONS_PROP_LOUD_VOLUME,
    OPTIONS_PROP_LOUD_WARNING_ENABLED,
    OPTIONS_N_PROPERTIES
};

static GParamSpec *m_lProperties[OPTIONS_N_PROPERTIES];

static void getProperty (GObject *pObject, guint nPropertyId, GValue *pValue, GParamSpec *pSpec)
{
    Options *self = OPTIONS (pObject);

    switch (nPropertyId)
    {
        case OPTIONS_PROP_MAX_VOLUME:
        {
            g_value_set_double (pValue, self->pPrivate->fMaxVolume);

            break;

        }
        case OPTIONS_PROP_LOUD_VOLUME:
        {
            g_value_set_uint (pValue, self->pPrivate->nLoudVolume);

            break;
        }
        case OPTIONS_PROP_LOUD_WARNING_ENABLED:
        {
            g_value_set_boolean (pValue, self->pPrivate->bLoudWarningEnabled);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void setProperty (GObject *pObject, guint nPropertyId, const GValue *pValue, GParamSpec *pSpec)
{
    Options *self = OPTIONS (pObject);

    switch (nPropertyId)
    {
        case OPTIONS_PROP_MAX_VOLUME:
        {
            gdouble fVolume = g_value_get_double (pValue);
            optionsSetMaxVolume (self, fVolume);

            break;

        }
        case OPTIONS_PROP_LOUD_VOLUME:
        {
            guint nVolume = g_value_get_uint (pValue);
            optionsSetLoudVolume (self, nVolume);

            break;
        }
        case OPTIONS_PROP_LOUD_WARNING_ENABLED:
        {
            gboolean bEnabled = g_value_get_boolean (pValue);
            optionsSetLoudWarningEnabled (self, bEnabled);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void settingsUpdate (Options *self)
{
    gboolean bEnabled = g_settings_get_boolean (self->pPrivate->pSettings, "warning-volume-enabled");
    optionsSetLoudWarningEnabled (self, bEnabled);
}

static void desktopSettingsUpdate (Options *self)
{
    gboolean bEnabled = g_settings_get_boolean (self->pPrivate->pDesktopSettings, self->pPrivate->sDesktopSettingsKey);
    gdouble fMaxVolume = 1.0;

    if (bEnabled)
    {
        fMaxVolume = (gdouble) PA_VOLUME_UI_MAX / (gdouble) PA_VOLUME_NORM;
    }

    optionsSetMaxVolume (self, fMaxVolume);
}

static void onDesktopSettingsChanged (GSettings *pSettings G_GNUC_UNUSED, const gchar *sKey G_GNUC_UNUSED, gpointer pUserData)
{
    Options *self = OPTIONS (pUserData);
    desktopSettingsUpdate (self);
}

static void desktopSettingsInit (Options *self)
{
    const gchar *sSchemaId = NULL;
    const gchar *sKey = NULL;
    gboolean bMate = ayatana_common_utils_is_mate ();

    if (bMate)
    {
        sSchemaId = "org.mate.sound";
        sKey = "volume-overamplifiable";
    }
    else
    {
        gboolean bBudgie = ayatana_common_utils_is_budgie ();

        if (bBudgie)
        {
            sSchemaId = "com.solus-project.budgie-raven";
            sKey = "allow-volume-overdrive";
        }
    }

    if (sSchemaId == NULL || sKey == NULL)
    {
        return;
    }

    GSettingsSchemaSource *pSchemaSource = g_settings_schema_source_get_default ();

    if (pSchemaSource == NULL)
    {
        g_debug ("Unable to access GSettings schemas for desktop volume configuration");

        return;
    }

    GSettingsSchema *pSchema = g_settings_schema_source_lookup (pSchemaSource, sSchemaId, TRUE);

    if (pSchema == NULL)
    {
        g_debug ("Desktop volume schema '%s' is unavailable", sSchemaId);

        return;
    }

    gboolean bHasKey = g_settings_schema_has_key (pSchema, sKey);

    if (!bHasKey)
    {
        g_debug ("Desktop volume setting '%s' is unavailable in schema '%s'", sKey, sSchemaId);
        g_settings_schema_unref (pSchema);

        return;
    }

    self->pPrivate->pDesktopSettings = g_settings_new_full (pSchema, NULL, NULL);
    self->pPrivate->sDesktopSettingsKey = sKey;
    g_settings_schema_unref (pSchema);

    gchar *sSignal = g_strdup_printf ("changed::%s", sKey);
    self->pPrivate->nDesktopSettingsChangedId = g_signal_connect (self->pPrivate->pDesktopSettings, sSignal, G_CALLBACK (onDesktopSettingsChanged), self);
    g_free (sSignal);

    desktopSettingsUpdate (self);
}

static void onSettingsChanged (GSettings *pSettings G_GNUC_UNUSED, const gchar *sKey G_GNUC_UNUSED, gpointer pUserData)
{
    Options *self = OPTIONS (pUserData);
    settingsUpdate (self);
}

static void finalize (GObject *pObject)
{
    Options *self = OPTIONS (pObject);

    if (self->pPrivate->pSettings != NULL && self->pPrivate->nChangedId != 0)
    {
        g_signal_handler_disconnect (self->pPrivate->pSettings, self->pPrivate->nChangedId);
    }

    if (self->pPrivate->pDesktopSettings != NULL && self->pPrivate->nDesktopSettingsChangedId != 0)
    {
        g_signal_handler_disconnect (self->pPrivate->pDesktopSettings, self->pPrivate->nDesktopSettingsChangedId);
    }

    g_clear_object (&self->pPrivate->pSettings);
    g_clear_object (&self->pPrivate->pDesktopSettings);

    G_OBJECT_CLASS (options_parent_class)->finalize (pObject);
}

static void options_class_init (OptionsClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->get_property = getProperty;
    pObjectClass->set_property = setProperty;
    pObjectClass->finalize = finalize;

    pa_volume_t nDefaultLoudVolume = pa_sw_volume_from_dB (-8.0);
    m_lProperties[OPTIONS_PROP_MAX_VOLUME] = g_param_spec_double ("max-volume", "Maximum volume", "Maximum permitted volume", 0.0, 10.0, 1.0, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[OPTIONS_PROP_LOUD_VOLUME] = g_param_spec_uint ("loud-volume", "Loud volume", "PulseAudio volume at the warning threshold", 0, PA_VOLUME_MAX, nDefaultLoudVolume, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[OPTIONS_PROP_LOUD_WARNING_ENABLED] = g_param_spec_boolean ("loud-warning-enabled", "Loud warning enabled", "Whether high-volume warnings are enabled", TRUE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties (pObjectClass, OPTIONS_N_PROPERTIES, m_lProperties);
}

static void options_init (Options *self)
{
    self->pPrivate = options_get_instance_private (self);
    self->pPrivate->fMaxVolume = 1.0;
    self->pPrivate->nLoudVolume = pa_sw_volume_from_dB (-8.0);
    self->pPrivate->bLoudWarningEnabled = TRUE;
    self->pPrivate->pSettings = NULL;
    self->pPrivate->nChangedId = 0;
    self->pPrivate->pDesktopSettings = NULL;
    self->pPrivate->sDesktopSettingsKey = NULL;
    self->pPrivate->nDesktopSettingsChangedId = 0;
}

gdouble optionsGetMaxVolume (Options *self)
{
    g_return_val_if_fail (IS_OPTIONS (self), 1.0);

    return self->pPrivate->fMaxVolume;
}

void optionsSetMaxVolume (Options *self, gdouble fVolume)
{
    g_return_if_fail (IS_OPTIONS (self));

    if (self->pPrivate->fMaxVolume == fVolume)
    {
        return;
    }

    self->pPrivate->fMaxVolume = fVolume;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[OPTIONS_PROP_MAX_VOLUME]);
}

guint optionsGetLoudVolume (Options *self)
{
    g_return_val_if_fail (IS_OPTIONS (self), PA_VOLUME_INVALID);

    return self->pPrivate->nLoudVolume;
}

void optionsSetLoudVolume (Options *self, guint nVolume)
{
    g_return_if_fail (IS_OPTIONS (self));

    if (self->pPrivate->nLoudVolume == nVolume)
    {
        return;
    }

    self->pPrivate->nLoudVolume = nVolume;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[OPTIONS_PROP_LOUD_VOLUME]);
}

gboolean optionsGetLoudWarningEnabled (Options *self)
{
    g_return_val_if_fail (IS_OPTIONS (self), FALSE);

    return self->pPrivate->bLoudWarningEnabled;
}

void optionsSetLoudWarningEnabled (Options *self, gboolean bEnabled)
{
    g_return_if_fail (IS_OPTIONS (self));

    if (self->pPrivate->bLoudWarningEnabled == bEnabled)
    {
        return;
    }

    self->pPrivate->bLoudWarningEnabled = bEnabled;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[OPTIONS_PROP_LOUD_WARNING_ENABLED]);
}

gint64 optionsGetWarningVolumeApprovedUntil (Options *self)
{
    g_return_val_if_fail (IS_OPTIONS (self), 0);

    if (self->pPrivate->pSettings == NULL)
    {
        return 0;
    }

    gint64 nExpiresAt = g_settings_get_int64 (self->pPrivate->pSettings, "warning-volume-approved-until");

    return nExpiresAt;
}

void optionsSetWarningVolumeApprovedUntil (Options *self, gint64 nExpiresAt)
{
    g_return_if_fail (IS_OPTIONS (self));

    if (self->pPrivate->pSettings == NULL)
    {
        return;
    }

    g_settings_set_int64 (self->pPrivate->pSettings, "warning-volume-approved-until", nExpiresAt);
}

Options* options_new (void)
{
    Options *self = g_object_new (OPTIONS_TYPE, NULL);
    self->pPrivate->pSettings = g_settings_new ("org.ayatana.appindicator.sound");
    self->pPrivate->nChangedId = g_signal_connect (self->pPrivate->pSettings, "changed::warning-volume-enabled", G_CALLBACK (onSettingsChanged), self);
    settingsUpdate (self);
    desktopSettingsInit (self);

    return self;
}
