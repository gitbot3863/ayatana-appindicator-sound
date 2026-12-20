#include "volume-warning.h"
#include "notification.h"

G_DEFINE_TYPE_WITH_PRIVATE (VolumeWarning, volumeWarning, G_TYPE_OBJECT)

enum
{
    WARNING_PROP_0,
    WARNING_PROP_HEADPHONES_ACTIVE,
    WARNING_PROP_ACTIVE,
    WARNING_PROP_HIGH_VOLUME,
    WARNING_PROP_APPROVED,
    WARNING_PROP_LIMITED,
    WARNING_PROP_MULTIMEDIA_ACTIVE,
    WARNING_PROP_OUTPUT_VOLUME,
    WARNING_N_PROPERTIES
};

static GParamSpec *m_lProperties[WARNING_N_PROPERTIES];
static const gint64 m_nApprovalDurationUsec = G_GINT64_CONSTANT (20) * 60 * 60 * G_USEC_PER_SEC;

static void setActiveInternal (VolumeWarning *self, gboolean bActive)
{
    if (self->pPrivate->bActive == bActive)
    {
        return;
    }

    self->pPrivate->bActive = bActive;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_ACTIVE]);
}

static void setApprovedInternal (VolumeWarning *self, gboolean bApproved)
{
    if (self->pPrivate->bApproved == bApproved)
    {
        return;
    }

    self->pPrivate->bApproved = bApproved;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_APPROVED]);
}

static void setLimitedInternal (VolumeWarning *self, gboolean bLimited)
{
    if (self->pPrivate->bLimited == bLimited)
    {
        return;
    }

    self->pPrivate->bLimited = bLimited;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_LIMITED]);
}

static void setMultimediaActiveInternal (VolumeWarning *self, gboolean bActive)
{
    if (self->pPrivate->bMultimediaActive == bActive)
    {
        return;
    }

    self->pPrivate->bMultimediaActive = bActive;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_MULTIMEDIA_ACTIVE]);
}

static void setOutputVolumeInternal (VolumeWarning *self, pa_volume_t nVolume)
{
    if (self->pPrivate->nOutputVolume == nVolume)
    {
        return;
    }

    self->pPrivate->nOutputVolume = nVolume;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_OUTPUT_VOLUME]);
}

static void getProperty (GObject *pObject, guint nPropertyId, GValue *pValue, GParamSpec *pSpec)
{
    VolumeWarning *self = VOLUME_WARNING (pObject);

    switch (nPropertyId)
    {
        case WARNING_PROP_HEADPHONES_ACTIVE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bHeadphonesActive);

            break;
        }
        case WARNING_PROP_ACTIVE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bActive);

            break;
        }
        case WARNING_PROP_HIGH_VOLUME:
        {
            g_value_set_boolean (pValue, self->pPrivate->bHighVolume);

            break;
        }
        case WARNING_PROP_APPROVED:
        {
            g_value_set_boolean (pValue, self->pPrivate->bApproved);

            break;
        }
        case WARNING_PROP_LIMITED:
        {
            g_value_set_boolean (pValue, self->pPrivate->bLimited);

            break;
        }
        case WARNING_PROP_MULTIMEDIA_ACTIVE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bMultimediaActive);

            break;
        }
        case WARNING_PROP_OUTPUT_VOLUME:
        {
            g_value_set_uint (pValue, self->pPrivate->nOutputVolume);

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
    VolumeWarning *self = VOLUME_WARNING (pObject);

    switch (nPropertyId)
    {
        case WARNING_PROP_HEADPHONES_ACTIVE:
        {
            gboolean bActive = g_value_get_boolean (pValue);
            volumeWarningSetHeadphonesActive (self, bActive);

            break;
        }
        case WARNING_PROP_ACTIVE:
        {
            gboolean bActive = g_value_get_boolean (pValue);
            setActiveInternal (self, bActive);

            break;
        }
        case WARNING_PROP_HIGH_VOLUME:
        {
            gboolean bHighVolume = g_value_get_boolean (pValue);
            volumeWarningSetHighVolume (self, bHighVolume);

            break;
        }
        case WARNING_PROP_APPROVED:
        {
            gboolean bApproved = g_value_get_boolean (pValue);
            setApprovedInternal (self, bApproved);

            break;
        }
        case WARNING_PROP_MULTIMEDIA_ACTIVE:
        {
            gboolean bActive = g_value_get_boolean (pValue);
            setMultimediaActiveInternal (self, bActive);

            break;
        }
        case WARNING_PROP_OUTPUT_VOLUME:
        {
            guint nVolume = g_value_get_uint (pValue);
            setOutputVolumeInternal (self, nVolume);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void updateApproved (VolumeWarning *self)
{
    gint64 nNow = g_get_monotonic_time ();

    if (self->pPrivate->nApprovedUntil != 0 && self->pPrivate->nApprovedUntil < nNow)
    {
        self->pPrivate->nApprovedUntil = 0;
        optionsSetWarningVolumeApprovedUntil (self->pPrivate->pOptions, 0);
    }

    gboolean bApproved = self->pPrivate->nApprovedUntil != 0;

    if (self->pPrivate->bApproved != bApproved)
    {
        g_debug ("Changing approved from %d to %d", self->pPrivate->bApproved, bApproved);
        setApprovedInternal (self, bApproved);
    }
}

static gboolean onApprovedTimeout (gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);

    self->pPrivate->nApprovedTimer = 0;
    updateApproved (self);

    return G_SOURCE_REMOVE;
}

static void updateApprovedTimer (VolumeWarning *self)
{
    if (self->pPrivate->nApprovedTimer != 0)
    {
        g_source_remove (self->pPrivate->nApprovedTimer);
        self->pPrivate->nApprovedTimer = 0;
    }

    if (self->pPrivate->nApprovedUntil == 0)
    {
        return;
    }

    gint64 nExpiresAt = self->pPrivate->nApprovedUntil;
    gint64 nNow = g_get_monotonic_time ();
    guint nSecondsLeft = 0;

    if (nExpiresAt > nNow)
    {
        nSecondsLeft = 1 + (guint) ((nExpiresAt - nNow) / G_USEC_PER_SEC);
        self->pPrivate->nApprovedTimer = g_timeout_add_seconds (nSecondsLeft, onApprovedTimeout, self);
    }
}

void volumeWarningSetHighVolume (VolumeWarning *self, gboolean bHighVolume)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    if (self->pPrivate->bHighVolume == bHighVolume)
    {
        return;
    }

    self->pPrivate->bHighVolume = bHighVolume;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_HIGH_VOLUME]);
}

static void onNotificationResponded (Notification *pNotification G_GNUC_UNUSED, guint nResponse, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningClass *pClass = VOLUME_WARNING_GET_CLASS (self);

    if (nResponse == NOTIFICATION_RESPONSE_OK)
    {
        setLimitedInternal (self, FALSE);
        volumeWarningSetApproved (self, TRUE);

        if (pClass->soundSystemSetOutputVolume != NULL)
        {
            pClass->soundSystemSetOutputVolume (self, self->pPrivate->nOkVolume);
        }
    }
    else
    {
        setLimitedInternal (self, TRUE);
    }

    volumeWarningSetHighVolume (self, FALSE);
    setActiveInternal (self, FALSE);
    self->pPrivate->nOkVolume = PA_VOLUME_INVALID;
}

static gboolean showWarning (VolumeWarning *self, pa_volume_t nVolume)
{
    if (self->pPrivate->bActive)
    {
        self->pPrivate->nOkVolume = nVolume;

        return TRUE;
    }

    self->pPrivate->nOkVolume = nVolume;
    setActiveInternal (self, TRUE);
    gboolean bShown = notificationShowWarning (self->pPrivate->pNotification);
    g_debug ("High-volume warning notification %s", bShown ? "shown" : "could not be shown");

    return bShown;
}

static void updateHighVolume (VolumeWarning *self)
{
    VolumeWarningClass *pClass = VOLUME_WARNING_GET_CLASS (self);

    if (!self->pPrivate->bInitialized)
    {
        return;
    }

    guint nLoudVolume = optionsGetLoudVolume (self->pPrivate->pOptions);
    gboolean bWarningEnabled = optionsGetLoudWarningEnabled (self->pPrivate->pOptions);
    gdouble fLoudVolumeDb = pa_sw_volume_to_dB (nLoudVolume);

    if (self->pPrivate->nOutputVolume == PA_VOLUME_INVALID)
    {
        g_debug ("Volume warning check: default output volume unavailable, threshold %.1f dB (enabled=%d, headphones=%d, multimedia-active=%d, approved=%d, limited=%d)", fLoudVolumeDb, bWarningEnabled, self->pPrivate->bHeadphonesActive, self->pPrivate->bMultimediaActive, self->pPrivate->bApproved, self->pPrivate->bLimited);
    }
    else
    {
        gdouble fOutputVolumeDb = pa_sw_volume_to_dB (self->pPrivate->nOutputVolume);
        g_debug ("Volume warning check: default output volume %.1f dB, threshold %.1f dB (enabled=%d, headphones=%d, multimedia-active=%d, approved=%d, limited=%d)", fOutputVolumeDb, fLoudVolumeDb, bWarningEnabled, self->pPrivate->bHeadphonesActive, self->pPrivate->bMultimediaActive, self->pPrivate->bApproved, self->pPrivate->bLimited);
    }

    if (!bWarningEnabled || !self->pPrivate->bMultimediaActive)
    {
        setLimitedInternal (self, FALSE);
    }

    if ((!bWarningEnabled || !self->pPrivate->bHeadphonesActive || !self->pPrivate->bMultimediaActive) && self->pPrivate->bActive)
    {
        notificationClose (self->pPrivate->pNotification);
        volumeWarningSetHighVolume (self, FALSE);
        setActiveInternal (self, FALSE);
        self->pPrivate->nOkVolume = PA_VOLUME_INVALID;
    }

    if (self->pPrivate->bLimited && self->pPrivate->nOutputVolume != PA_VOLUME_INVALID && self->pPrivate->nOutputVolume > nLoudVolume)
    {
        if (pClass->soundSystemSetOutputVolume != NULL)
        {
            pClass->soundSystemSetOutputVolume (self, nLoudVolume);
        }
    }

    gboolean bNewValue = bWarningEnabled && self->pPrivate->bHeadphonesActive && self->pPrivate->bMultimediaActive && !self->pPrivate->bApproved && !self->pPrivate->bLimited && self->pPrivate->nOutputVolume != PA_VOLUME_INVALID && self->pPrivate->nOutputVolume > nLoudVolume;

    if (bNewValue && !self->pPrivate->bActive)
    {
        gboolean bShown = showWarning (self, self->pPrivate->nOutputVolume);
        guint nLoudVolume = optionsGetLoudVolume (self->pPrivate->pOptions);

        if (pClass->soundSystemSetOutputVolume != NULL)
        {
            pClass->soundSystemSetOutputVolume (self, nLoudVolume);
        }

        if (!bShown)
        {
            onNotificationResponded (self->pPrivate->pNotification, NOTIFICATION_RESPONSE_CANCEL, self);
        }
    }

    bNewValue = bWarningEnabled && self->pPrivate->bHeadphonesActive && self->pPrivate->bMultimediaActive && !self->pPrivate->bApproved && !self->pPrivate->bLimited && self->pPrivate->nOutputVolume != PA_VOLUME_INVALID && self->pPrivate->nOutputVolume > nLoudVolume;

    if (self->pPrivate->bHighVolume != bNewValue)
    {
        g_debug ("changing high_volume from %d to %d", self->pPrivate->bHighVolume, bNewValue);
        volumeWarningSetHighVolume (self, bNewValue);
    }
}

static void onNotifyChanged (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);

    updateHighVolume (self);
}

static void finalize (GObject *pObject)
{
    VolumeWarning *self = VOLUME_WARNING (pObject);

    if (self->pPrivate->nApprovedTimer != 0)
    {
        g_source_remove (self->pPrivate->nApprovedTimer);
        self->pPrivate->nApprovedTimer = 0;
    }

    if (self->pPrivate->pNotification != NULL && self->pPrivate->nResponseId != 0)
    {
        g_signal_handler_disconnect (self->pPrivate->pNotification, self->pPrivate->nResponseId);
    }

    if (self->pPrivate->pOptions != NULL)
    {
        guint nIndex = 0;

        for (nIndex = 0; nIndex < G_N_ELEMENTS (self->pPrivate->nOptionsNotifyIds); nIndex++)
        {
            if (self->pPrivate->nOptionsNotifyIds[nIndex] != 0)
            {
                g_signal_handler_disconnect (self->pPrivate->pOptions, self->pPrivate->nOptionsNotifyIds[nIndex]);
                self->pPrivate->nOptionsNotifyIds[nIndex] = 0;
            }
        }
    }

    g_clear_object (&self->pPrivate->pNotification);
    g_clear_object (&self->pPrivate->pOptions);

    G_OBJECT_CLASS (volumeWarning_parent_class)->finalize (pObject);
}

static void volumeWarning_class_init (VolumeWarningClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->get_property = getProperty;
    pObjectClass->set_property = setProperty;
    pObjectClass->finalize = finalize;

    m_lProperties[WARNING_PROP_HEADPHONES_ACTIVE] = g_param_spec_boolean ("headphones-active", "Headphones active", "Whether headphones are active", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_ACTIVE] = g_param_spec_boolean ("active", "Warning active", "Whether the warning is currently displayed", FALSE, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_HIGH_VOLUME] = g_param_spec_boolean ("high-volume", "High volume", "Whether unapproved high volume is active", FALSE, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_APPROVED] = g_param_spec_boolean ("approved", "Approved", "Whether high volume was recently approved", FALSE, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_LIMITED] = g_param_spec_boolean ("limited", "Volume limited", "Whether volume is limited after a dismissed warning", FALSE, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_MULTIMEDIA_ACTIVE] = g_param_spec_boolean ("multimedia-active", "Multimedia active", "Whether multimedia playback is active", FALSE, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[WARNING_PROP_OUTPUT_VOLUME] = g_param_spec_uint ("output-volume", "Output volume", "Current default output volume", 0, PA_VOLUME_INVALID, PA_VOLUME_INVALID, G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

    g_object_class_install_properties (pObjectClass, WARNING_N_PROPERTIES, m_lProperties);
}

static void volumeWarning_init (VolumeWarning *self)
{
    self->pPrivate = volumeWarning_get_instance_private (self);
    self->pPrivate->nOutputVolume = PA_VOLUME_INVALID;
    self->pPrivate->nOkVolume = PA_VOLUME_INVALID;
}

void volumeWarningInitialize (VolumeWarning *self, Options *pOptions)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));
    g_return_if_fail (IS_OPTIONS (pOptions));

    if (self->pPrivate->bInitialized)
    {
        return;
    }

    self->pPrivate->pOptions = g_object_ref (pOptions);
    self->pPrivate->pNotification = notification_new (NOTIFICATION_KIND_WARNING);
    self->pPrivate->nResponseId = g_signal_connect (self->pPrivate->pNotification, "user-responded", G_CALLBACK (onNotificationResponded), self);
    gint64 nPersistedExpiresAt = optionsGetWarningVolumeApprovedUntil (pOptions);
    gint64 nNowReal = g_get_real_time ();

    if (nPersistedExpiresAt > nNowReal)
    {
        gint64 nRemainingUsec = nPersistedExpiresAt - nNowReal;
        gint64 nNowMonotonic = g_get_monotonic_time ();
        self->pPrivate->nApprovedUntil = nNowMonotonic + nRemainingUsec;
    }
    else if (nPersistedExpiresAt != 0)
    {
        optionsSetWarningVolumeApprovedUntil (pOptions, 0);
    }

    self->pPrivate->nSelfNotifyIds[0] = g_signal_connect (self, "notify::output-volume", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->nSelfNotifyIds[1] = g_signal_connect (self, "notify::multimedia-active", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->nSelfNotifyIds[2] = g_signal_connect (self, "notify::headphones-active", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->nSelfNotifyIds[3] = g_signal_connect (self, "notify::approved", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->nOptionsNotifyIds[0] = g_signal_connect (pOptions, "notify::loud-volume", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->nOptionsNotifyIds[1] = g_signal_connect (pOptions, "notify::loud-warning-enabled", G_CALLBACK (onNotifyChanged), self);
    self->pPrivate->bInitialized = TRUE;
    updateApproved (self);
    updateApprovedTimer (self);
    updateHighVolume (self);
}

void volumeWarningUserKeypress (VolumeWarning *self, VolumeWarningKey eKey)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    if (eKey == VOLUME_WARNING_KEY_VOLUME_DOWN && self->pPrivate->bActive)
    {
        notificationClose (NOTIFICATION (self->pPrivate->pNotification));
        onNotificationResponded (self->pPrivate->pNotification, NOTIFICATION_RESPONSE_CANCEL, self);
    }
}

gboolean volumeWarningGetActive (VolumeWarning *self)
{
    g_return_val_if_fail (IS_VOLUME_WARNING (self), FALSE);

    return self->pPrivate->bActive;
}

gboolean volumeWarningGetHighVolume (VolumeWarning *self)
{
    g_return_val_if_fail (IS_VOLUME_WARNING (self), FALSE);

    return self->pPrivate->bHighVolume;
}

gboolean volumeWarningGetLimited (VolumeWarning *self)
{
    g_return_val_if_fail (IS_VOLUME_WARNING (self), FALSE);

    return self->pPrivate->bLimited;
}

void volumeWarningSetHeadphonesActive (VolumeWarning *self, gboolean bActive)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    if (self->pPrivate->bHeadphonesActive == bActive)
    {
        return;
    }

    self->pPrivate->bHeadphonesActive = bActive;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[WARNING_PROP_HEADPHONES_ACTIVE]);
}

gboolean volumeWarningGetApproved (VolumeWarning *self)
{
    g_return_val_if_fail (IS_VOLUME_WARNING (self), FALSE);

    return self->pPrivate->bApproved;
}

void volumeWarningSetApproved (VolumeWarning *self, gboolean bApproved)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    if (bApproved)
    {
        gint64 nNowMonotonic = g_get_monotonic_time ();
        gint64 nNowReal = g_get_real_time ();
        self->pPrivate->nApprovedUntil = nNowMonotonic + m_nApprovalDurationUsec;
        gint64 nExpiresAt = nNowReal + m_nApprovalDurationUsec;
        optionsSetWarningVolumeApprovedUntil (self->pPrivate->pOptions, nExpiresAt);
    }
    else
    {
        self->pPrivate->nApprovedUntil = 0;
        optionsSetWarningVolumeApprovedUntil (self->pPrivate->pOptions, 0);
    }

    setApprovedInternal (self, bApproved);
    updateApprovedTimer (self);
}

void volumeWarningSetMultimediaActive (VolumeWarning *self, gboolean bActive)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    setMultimediaActiveInternal (self, bActive);
}

void volumeWarningSetOutputVolume (VolumeWarning *self, pa_volume_t nVolume)
{
    g_return_if_fail (IS_VOLUME_WARNING (self));

    setOutputVolumeInternal (self, nVolume);
}

gboolean volumeWarningCheckRequestedVolume (VolumeWarning *self, gdouble fVolume)
{
    g_return_val_if_fail (IS_VOLUME_WARNING (self), FALSE);

    pa_volume_t nVolume = (pa_volume_t) ((PA_VOLUME_NORM - PA_VOLUME_MUTED) * fVolume + PA_VOLUME_MUTED);

    if (self->pPrivate->bActive)
    {
        self->pPrivate->nOkVolume = nVolume;

        return TRUE;
    }

    guint nLoudVolume = optionsGetLoudVolume (self->pPrivate->pOptions);
    gboolean bWarningEnabled = optionsGetLoudWarningEnabled (self->pPrivate->pOptions);
    gboolean bCanWarn = self->pPrivate->bInitialized && bWarningEnabled && self->pPrivate->bHeadphonesActive && self->pPrivate->bMultimediaActive && !self->pPrivate->bApproved && !self->pPrivate->bLimited;

    if (!bCanWarn || nVolume <= nLoudVolume)
    {
        return FALSE;
    }

    gboolean bShown = showWarning (self, nVolume);

    if (!bShown)
    {
        onNotificationResponded (self->pPrivate->pNotification, NOTIFICATION_RESPONSE_CANCEL, self);
    }

    return TRUE;
}
