#include "volume-control.h"

G_DEFINE_TYPE_WITH_PRIVATE (VolumeControl, volumeControl, G_TYPE_OBJECT)

enum
{
    CONTROL_PROP_0,
    CONTROL_PROP_READY,
    CONTROL_PROP_ACTIVE_MIC,
    CONTROL_PROP_MUTE,
    CONTROL_PROP_IS_PLAYING,
    CONTROL_PROP_VOLUME,
    CONTROL_PROP_MIC_VOLUME,
    CONTROL_N_PROPERTIES
};

enum
{
    CONTROL_SIGNAL_ACTIVE_OUTPUT_CHANGED,
    CONTROL_N_SIGNALS
};

static GParamSpec *m_lProperties[CONTROL_N_PROPERTIES];
static guint m_lSignals[CONTROL_N_SIGNALS];

static void getProperty (GObject *pObject, guint nPropertyId, GValue *pValue, GParamSpec *pSpec)
{
    VolumeControl *self = VOLUME_CONTROL (pObject);

    switch (nPropertyId)
    {
        case CONTROL_PROP_READY:
        {
            g_value_set_boolean (pValue, self->pPrivate->bReady);

            break;
        }
        case CONTROL_PROP_ACTIVE_MIC:
        {
            g_value_set_boolean (pValue, self->pPrivate->bActiveMic);

            break;
        }
        case CONTROL_PROP_MUTE:
        {
            gboolean bMute = volumeControlGetMute (self);
            g_value_set_boolean (pValue, bMute);

            break;
        }
        case CONTROL_PROP_IS_PLAYING:
        {
            g_value_set_boolean (pValue, self->pPrivate->bIsPlaying);

            break;
        }
        case CONTROL_PROP_VOLUME:
        {
            g_value_set_pointer (pValue, &self->pPrivate->cVolume);

            break;
        }
        case CONTROL_PROP_MIC_VOLUME:
        {
            gdouble fMicVolume = volumeControlGetMicVolume (self);
            g_value_set_double (pValue, fMicVolume);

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
    VolumeControl *self = VOLUME_CONTROL (pObject);

    switch (nPropertyId)
    {
        case CONTROL_PROP_READY:
        {
            gboolean bReady = g_value_get_boolean (pValue);

            if (self->pPrivate->bReady != bReady)
            {
                self->pPrivate->bReady = bReady;
                g_object_notify_by_pspec (pObject, m_lProperties[CONTROL_PROP_READY]);
            }

            break;
        }
        case CONTROL_PROP_ACTIVE_MIC:
        {
            gboolean bActive = g_value_get_boolean (pValue);
            volumeControlSetActiveMic (self, bActive);

            break;
        }
        case CONTROL_PROP_MUTE:
        {
            gboolean bMute = g_value_get_boolean (pValue);
            volumeControlSetMute (self, bMute);

            break;
        }
        case CONTROL_PROP_IS_PLAYING:
        {
            gboolean bPlaying = g_value_get_boolean (pValue);

            if (self->pPrivate->bIsPlaying != bPlaying)
            {
                self->pPrivate->bIsPlaying = bPlaying;
                g_object_notify_by_pspec (pObject, m_lProperties[CONTROL_PROP_IS_PLAYING]);
            }

            break;
        }
        case CONTROL_PROP_VOLUME:
        {
            VolumeControlVolume *pVolume = g_value_get_pointer (pValue);
            volumeControlSetVolume (self, pVolume);

            break;
        }
        case CONTROL_PROP_MIC_VOLUME:
        {
            gdouble fMicVolume = g_value_get_double (pValue);
            volumeControlSetMicVolume (self, fMicVolume);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void finalize (GObject *pObject)
{
    VolumeControl *self = VOLUME_CONTROL (pObject);
    g_clear_object (&self->pPrivate->pOptions);

    G_OBJECT_CLASS (volumeControl_parent_class)->finalize (pObject);
}

static void volumeControl_class_init (VolumeControlClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->get_property = getProperty;
    pObjectClass->set_property = setProperty;
    pObjectClass->finalize = finalize;

    m_lProperties[CONTROL_PROP_READY] = g_param_spec_boolean ("ready", "Ready", "Whether a default output is available", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[CONTROL_PROP_ACTIVE_MIC] = g_param_spec_boolean ("active-mic", "Active microphone", "Whether an external microphone is active", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[CONTROL_PROP_MUTE] = g_param_spec_boolean ("mute", "Muted", "Whether the output is muted", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[CONTROL_PROP_IS_PLAYING] = g_param_spec_boolean ("is-playing", "Playing", "Whether the default sink is playing", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[CONTROL_PROP_VOLUME] = g_param_spec_pointer ("volume", "Volume", "Current output volume and change reason", G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[CONTROL_PROP_MIC_VOLUME] = g_param_spec_double ("mic-volume", "Microphone volume", "Current microphone volume", 0.0, 10.0, 0.0, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

    g_object_class_install_properties (pObjectClass, CONTROL_N_PROPERTIES, m_lProperties);

    m_lSignals[CONTROL_SIGNAL_ACTIVE_OUTPUT_CHANGED] = g_signal_new ("active-output-changed", G_TYPE_FROM_CLASS (pClass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT);
}

static void volumeControl_init (VolumeControl *self)
{
    self->pPrivate = volumeControl_get_instance_private (self);
    self->pPrivate->cVolume.eReason = VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE;
}

void volumeControlSetOptions (VolumeControl *self, Options *pOptions)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));
    g_return_if_fail (IS_OPTIONS (pOptions));

    g_set_object (&self->pPrivate->pOptions, pOptions);
}

gboolean volumeControlGetActiveMic (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), FALSE);

    return self->pPrivate->bActiveMic;
}

void volumeControlSetActiveMic (VolumeControl *self, gboolean bActive)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    if (self->pPrivate->bActiveMic == bActive)
    {
        return;
    }

    self->pPrivate->bActiveMic = bActive;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[CONTROL_PROP_ACTIVE_MIC]);
}

gboolean volumeControlGetMute (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), FALSE);

    VolumeControlClass *pClass = VOLUME_CONTROL_GET_CLASS (self);

    if (pClass->getMute != NULL)
    {
        gboolean bMute = pClass->getMute (self);

        return bMute;
    }

    return self->pPrivate->bMute;
}

void volumeControlSetMuteInternal (VolumeControl *self, gboolean bMute)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    if (self->pPrivate->bMute == bMute)
    {
        return;
    }

    self->pPrivate->bMute = bMute;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[CONTROL_PROP_MUTE]);
}

void volumeControlSetMute (VolumeControl *self, gboolean bMute)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));
    VolumeControlClass *pClass = VOLUME_CONTROL_GET_CLASS (self);

    if (pClass->setMute != NULL)
    {
        pClass->setMute (self, bMute);
    }
}

gboolean volumeControlGetIsPlaying (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), FALSE);

    return self->pPrivate->bIsPlaying;
}

VolumeControlVolume* volumeControlGetVolume (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), NULL);

    return &self->pPrivate->cVolume;
}

void volumeControlSetVolume (VolumeControl *self, const VolumeControlVolume *pVolume)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    VolumeControlVolume cVolume = {0.0, VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE};

    if (pVolume != NULL)
    {
        cVolume = *pVolume;
    }

    self->pPrivate->cVolume = cVolume;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[CONTROL_PROP_VOLUME]);
}

gdouble volumeControlGetMicVolume (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), 0.0);

    VolumeControlClass *pClass = VOLUME_CONTROL_GET_CLASS (self);

    if (pClass->getMicVolume != NULL)
    {
        gdouble fVolume = pClass->getMicVolume (self);

        return fVolume;
    }

    return 0.0;
}

void volumeControlSetMicVolume (VolumeControl *self, gdouble fVolume)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    VolumeControlClass *pClass = VOLUME_CONTROL_GET_CLASS (self);

    if (pClass->setMicVolume != NULL)
    {
        pClass->setMicVolume (self, fVolume);
    }
}

VolumeControlActiveOutput volumeControlGetActiveOutput (VolumeControl *self)
{
    g_return_val_if_fail (IS_VOLUME_CONTROL (self), VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS);

    VolumeControlClass *pClass = VOLUME_CONTROL_GET_CLASS (self);

    if (pClass->getActiveOutput != NULL)
    {
        VolumeControlActiveOutput eOutput = pClass->getActiveOutput (self);

        return eOutput;
    }

    return VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS;
}

void volumeControlEmitActiveOutputChanged (VolumeControl *self, VolumeControlActiveOutput eOutput)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    g_signal_emit (self, m_lSignals[CONTROL_SIGNAL_ACTIVE_OUTPUT_CHANGED], 0, eOutput);
}

void volumeControlSetVolumeClamp (VolumeControl *self, gdouble fVolume, VolumeControlVolumeReasons eReason)
{
    g_return_if_fail (IS_VOLUME_CONTROL (self));

    gdouble fMaxVolume = 1.0;

    if (self->pPrivate->pOptions != NULL)
    {
        fMaxVolume = optionsGetMaxVolume (self->pPrivate->pOptions);
    }

    VolumeControlVolume cNewVolume = {0.0, eReason};
    cNewVolume.fVolume = CLAMP (fVolume, 0.0, fMaxVolume);
    volumeControlSetVolume (self, &cNewVolume);
}
