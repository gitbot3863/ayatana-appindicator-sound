#include "volume-control-pulse.h"

G_DEFINE_TYPE_WITH_PRIVATE (VolumeControlPulse, volumeControlPulse, VOLUME_CONTROL_TYPE)

static VolumeControlPulsePrivate* volumeControlPulseGetPrivate (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = VOLUME_CONTROL_PULSE (self)->pPrivate;

    return pPrivate;
}

static gboolean onReconnectTimeout (gpointer pUserData);

static pa_volume_t doubleToVolume (gdouble fVolume)
{
    gdouble fPulseVolume = (gdouble) (PA_VOLUME_NORM - PA_VOLUME_MUTED) * fVolume;

    return (pa_volume_t) (fPulseVolume + PA_VOLUME_MUTED);
}

static gdouble volumeToDouble (pa_volume_t nVolume)
{
    gdouble fVolume = (gdouble) (nVolume - PA_VOLUME_MUTED);

    return fVolume / (gdouble) (PA_VOLUME_NORM - PA_VOLUME_MUTED);
}

static VolumeControlActiveOutput getActiveOutput (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    return pPrivate->eActiveOutput;
}

static void sinkInfoForProperties (pa_context *pContext, const pa_sink_info *pSink, gint nEol, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pContext != pPrivate->pContext || nEol != 0 || pSink == NULL)
    {
        return;
    }

    gboolean bMute = volumeControlGetMute (self);

    if (bMute != (gboolean) pSink->mute)
    {
        volumeControlSetMuteInternal (self, pSink->mute);
    }

    gboolean bPlaying = pSink->state == PA_SINK_RUNNING;
    g_object_set (self, "is-playing", bPlaying, NULL);

    gint nHeadphonesNameComp = g_strcmp0 (pSink->name, "indicator_sound_test_headphones");
    gboolean bTestHeadphones = nHeadphonesNameComp == 0;
    gboolean bHeadphones = FALSE;
    const gchar *sPortName = NULL;

    if (bTestHeadphones)
    {
        bHeadphones = TRUE;
    }
    else if (pSink->active_port != NULL)
    {
        sPortName = pSink->active_port->name;
        const gchar *sHeadsetMatch = g_strrstr (sPortName, "headset");
        const gchar *sHeadphoneMatch = g_strrstr (sPortName, "headphone");
        bHeadphones = sHeadsetMatch != NULL || sHeadphoneMatch != NULL;
    }

    const gchar *sBus = NULL;

    if (pSink->proplist != NULL)
    {
        sBus = pa_proplist_gets (pSink->proplist, PA_PROP_DEVICE_BUS);
    }

    gint nBluetoothComp = g_strcmp0 (sBus, "bluetooth");
    gint nUsbComp = g_strcmp0 (sBus, "usb");
    gint nHdmiComp = g_strcmp0 (sBus, "hdmi");
    gboolean bBluetooth = nBluetoothComp == 0;
    gboolean bUsb = nUsbComp == 0;
    gboolean bHdmi = nHdmiComp == 0;
    VolumeControlActiveOutput eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS;

    if (bHeadphones)
    {
        if (bBluetooth)
        {
            eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES;
        }
        else if (bUsb)
        {
            eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES;
        }
        else if (bHdmi)
        {
            eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES;
        }
        else
        {
            eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES;
        }
    }
    else if (bBluetooth)
    {
        eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_SPEAKER;
    }
    else if (bUsb)
    {
        eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_USB_SPEAKER;
    }
    else if (bHdmi)
    {
        eOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_SPEAKER;
    }

    if (pPrivate->eActiveOutput != eOutput)
    {
        pPrivate->eActiveOutput = eOutput;
        volumeControlEmitActiveOutputChanged (VOLUME_CONTROL (self), eOutput);
    }

    pa_volume_t nVolume = pa_cvolume_max (&pSink->volume);
    gdouble fVolumeDb = pa_sw_volume_to_dB (nVolume);
    g_debug ("Default sink '%s' volume: %.1f dB (muted=%d)", pSink->name, fVolumeDb, pSink->mute);
    gdouble fVolume = volumeToDouble (nVolume);
    VolumeControlVolume *pVolume = volumeControlGetVolume (VOLUME_CONTROL (self));

    if (pVolume->fVolume != fVolume)
    {
        VolumeControlVolume cNewVolume = {fVolume, VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE};
        volumeControlSetVolume (VOLUME_CONTROL (self), &cNewVolume);
    }

    g_object_set (self, "ready", TRUE, NULL);

    return;
}

static void sinkInfoByName (pa_context *pContext, const pa_server_info *pServer, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pContext != pPrivate->pContext)
    {
        return;
    }

    if (pServer == NULL || pServer->default_sink_name == NULL)
    {
        g_object_set (self, "ready", FALSE, NULL);

        return;
    }

    pa_context_get_sink_info_by_name (pContext, pServer->default_sink_name, sinkInfoForProperties, self);
}

static void sourceInfo (pa_context *pContext G_GNUC_UNUSED, const pa_source_info *pSource, gint nEol, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (nEol != 0 || pSource == NULL)
    {
        return;
    }

    const gchar *sTestMicMatch = g_strstr_len (pSource->name, -1, "indicator_sound_test_mic");
    gboolean bExternal = sTestMicMatch != NULL;
    const gchar *sPortName = NULL;

    if (!bExternal && pSource->active_port != NULL)
    {
        sPortName = pSource->active_port->name;
        const gchar *sHeadphoneMatch = g_strrstr (sPortName, "headphone");
        const gchar *sHeadsetMatch = g_strrstr (sPortName, "headset");
        const gchar *sMicMatch = g_strrstr (sPortName, "mic");
        const gchar *sInternalMatch = g_strrstr (sPortName, "internal");
        const gchar *sBuiltinMatch = g_strrstr (sPortName, "builtin");
        bExternal = (sHeadphoneMatch != NULL || sHeadsetMatch != NULL || sMicMatch != NULL) && sInternalMatch == NULL && sBuiltinMatch == NULL;
    }

    if (bExternal)
    {
        pPrivate->bExternalMicDetected = TRUE;
        volumeControlSetActiveMic (VOLUME_CONTROL (self), TRUE);
    }
    else
    {
        pPrivate->bExternalMicDetected = FALSE;
        volumeControlSetActiveMic (VOLUME_CONTROL (self), pPrivate->bSourceSinkMicActivated);
    }

    gdouble fVolume = volumeToDouble (pSource->volume.values[0]);

    if (pPrivate->fMicVolume != fVolume)
    {
        pPrivate->fMicVolume = fVolume;
        g_object_notify (G_OBJECT (self), "mic-volume");
    }

    return;
}

static void onSourceInfoByName (pa_context *pContext, const pa_server_info *pServer, gpointer pUserData)
{
    if (pServer != NULL)
    {
        pa_context_get_source_info_by_name (pContext, pServer->default_source_name, sourceInfo, pUserData);
    }
}

static void updateSink (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->pContext != NULL)
    {
        pa_context_get_server_info (pPrivate->pContext, sinkInfoByName, self);
    }
}

static void updateSource (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->pContext != NULL)
    {
        pa_context_get_server_info (pPrivate->pContext, onSourceInfoByName, self);
    }
}

static void onSourceOutputInfo (pa_context *pContext G_GNUC_UNUSED, const pa_source_output_info *pInfo, gint nEol, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (nEol != 0 || pInfo == NULL)
    {
        return;
    }

    const gchar *sRole = NULL;

    if (pInfo->proplist != NULL)
    {
        sRole = pa_proplist_gets (pInfo->proplist, PA_PROP_MEDIA_ROLE);
    }

    gint nProductionRoleComp = g_strcmp0 (sRole, "production");
    gboolean bProductionRole = nProductionRoleComp == 0;

    if (bProductionRole)
    {
        pPrivate->bSourceSinkMicActivated = TRUE;
        volumeControlSetActiveMic (VOLUME_CONTROL (self), TRUE);
    }

    return;
}

static void onSubscription (pa_context *pContext, pa_subscription_event_type_t eType, guint32 nIndex, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pContext != pPrivate->pContext)
    {
        return;
    }

    pa_subscription_event_type_t eFacility = eType & PA_SUBSCRIPTION_EVENT_FACILITY_MASK;
    pa_subscription_event_type_t eKind = eType & PA_SUBSCRIPTION_EVENT_TYPE_MASK;

    switch (eFacility)
    {
        case PA_SUBSCRIPTION_EVENT_SINK:
        {
            updateSink (self);

            break;

        }
        case PA_SUBSCRIPTION_EVENT_SOURCE:
        {
            updateSource (self);

            break;
        }
        case PA_SUBSCRIPTION_EVENT_SERVER:
        {
            updateSink (self);
            updateSource (self);

            break;
        }
        case PA_SUBSCRIPTION_EVENT_SOURCE_OUTPUT:
        {
            if (eKind == PA_SUBSCRIPTION_EVENT_NEW)
            {
                pa_context_get_source_output_info (pContext, nIndex, onSourceOutputInfo, self);
            }
            else if (eKind == PA_SUBSCRIPTION_EVENT_REMOVE)
            {
                pPrivate->bSourceSinkMicActivated = FALSE;
                volumeControlSetActiveMic (VOLUME_CONTROL (self), pPrivate->bExternalMicDetected);
            }

            break;
        }
        default:
        {
            break;
        }
    }
}

static void onContextState (pa_context *pContext, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pContext != pPrivate->pContext)
    {
        return;
    }

    pa_context_state_t eState = pa_context_get_state (pContext);

    switch (eState)
    {
        case PA_CONTEXT_READY:
        {
            pa_context_set_subscribe_callback (pContext, onSubscription, self);
            g_object_set (self, "ready", FALSE, NULL);
            pa_context_subscribe (pContext, PA_SUBSCRIPTION_MASK_SERVER | PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE | PA_SUBSCRIPTION_MASK_SOURCE_OUTPUT, NULL, NULL);
            updateSink (self);
            updateSource (self);

            break;

        }
        case PA_CONTEXT_FAILED:
        case PA_CONTEXT_TERMINATED:
        {
            g_object_set (self, "ready", FALSE, NULL);

            if (pPrivate->nReconnectTimer == 0)
            {
                pPrivate->nReconnectTimer = g_timeout_add_seconds (2, onReconnectTimeout, self);
            }

            break;
        }
        default:
        {
            g_object_set (self, "ready", FALSE, NULL);

            break;
        }
    }
}

static void reconnect (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->nReconnectTimer != 0)
    {
        pPrivate->nReconnectTimer = 0;
    }

    if (pPrivate->pContext != NULL)
    {
        pa_context_set_state_callback (pPrivate->pContext, NULL, NULL);
        pa_context_disconnect (pPrivate->pContext);
        pa_context_unref (pPrivate->pContext);
        pPrivate->pContext = NULL;
    }

    pa_proplist *pProperties = pa_proplist_new ();
    pa_mainloop_api *pMainloopApi = pa_glib_mainloop_get_api (pPrivate->pLoop);
    pPrivate->pContext = pa_context_new_with_proplist (pMainloopApi, NULL, pProperties);
    pa_proplist_free (pProperties);

    if (pPrivate->pContext == NULL)
    {
        g_warning ("Unable to create PulseAudio context");
        pPrivate->nReconnectTimer = g_timeout_add_seconds (2, onReconnectTimeout, self);

        return;
    }

    pa_context_set_state_callback (pPrivate->pContext, onContextState, self);
    const gchar *sServer = g_getenv ("PULSE_SERVER");
    gint nResult = pa_context_connect (pPrivate->pContext, sServer, PA_CONTEXT_NOFAIL, NULL);

    if (nResult < 0)
    {
        gint nError = pa_context_errno (pPrivate->pContext);
        const gchar *sError = pa_strerror (nError);
        g_warning ("pa_context_connect() failed: %s", sError);
    }
}

static gboolean onReconnectTimeout (gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    pPrivate->nReconnectTimer = 0;
    reconnect (self);

    return G_SOURCE_REMOVE;
}

static void onSinkListMute (pa_context *pContext, const pa_sink_info *pSink, gint nEol G_GNUC_UNUSED, gpointer pUserData)
{
    gpointer pTargetMute = g_object_get_data (G_OBJECT (pUserData), "target-mute");
    gboolean bMute = GPOINTER_TO_INT (pTargetMute);

    if (pSink != NULL)
    {
        pa_context_set_sink_mute_by_index (pContext, pSink->index, bMute, NULL, NULL);
    }
}

static void setMute (VolumeControl *self, gboolean bMute)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->pContext == NULL)
    {
        return;
    }

    pa_context_state_t eContextState = pa_context_get_state (pPrivate->pContext);
    gboolean bCurrentMute = volumeControlGetMute (self);

    if (eContextState != PA_CONTEXT_READY || bCurrentMute == bMute)
    {
        return;
    }

    volumeControlSetMuteInternal (self, bMute);
    g_object_set_data (G_OBJECT (self), "target-mute", GINT_TO_POINTER (bMute));
    pa_context_get_sink_info_list (pPrivate->pContext, onSinkListMute, self);

    if (pPrivate->pAccountsService != NULL)
    {
        accountsServiceAccessSetMute (pPrivate->pAccountsService, bMute);
    }
}

static void setVolumeSuccess (pa_context *pContext G_GNUC_UNUSED, gint nSuccess, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);

    if (nSuccess != 0)
    {
        g_object_notify (G_OBJECT (self), "volume");
    }
}

static void onSinkSetVolume (pa_context *pContext, const pa_sink_info *pSink, gint nEol, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);

    if (nEol != 0 || pSink == NULL)
    {
        return;
    }

    pa_cvolume cVolume = pSink->volume;
    VolumeControlVolume *pCurrentVolume = volumeControlGetVolume (self);
    pa_volume_t nVolume = doubleToVolume (pCurrentVolume->fVolume);
    pa_cvolume_scale (&cVolume, nVolume);
    pa_context_set_sink_volume_by_index (pContext, pSink->index, &cVolume, setVolumeSuccess, self);
}

static void onServerInfoForSetVolume (pa_context *pContext, const pa_server_info *pServer, gpointer pUserData)
{
    if (pServer != NULL)
    {
        pa_context_get_sink_info_by_name (pContext, pServer->default_sink_name, onSinkSetVolume, pUserData);
    }
    else
    {
        g_warning ("Could not get PulseAudio server info");
    }
}

static void onSetMicVolumeSuccess (pa_context *pContext G_GNUC_UNUSED, gint nSuccess, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);

    if (nSuccess != 0)
    {
        g_object_notify (G_OBJECT (self), "mic-volume");
    }
}

static void onSourceSetVolume (pa_context *pContext, const pa_server_info *pServer, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pServer == NULL)
    {
        return;
    }

    pa_volume_t nVolume = doubleToVolume (pPrivate->fMicVolume);
    pa_cvolume cVolume = {0};
    pa_cvolume_set (&cVolume, 1, nVolume);
    pa_context_set_source_volume_by_name (pContext, pServer->default_source_name, &cVolume, onSetMicVolumeSuccess, self);
}

static gdouble getMicVolume (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    return pPrivate->fMicVolume;
}

static void setMicVolume (VolumeControl *self, gdouble fVolume)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->pContext == NULL)
    {
        return;
    }

    pa_context_state_t eContextState = pa_context_get_state (pPrivate->pContext);

    if (eContextState != PA_CONTEXT_READY)
    {
        return;
    }

    pPrivate->fMicVolume = fVolume;
    pa_context_get_server_info (pPrivate->pContext, onSourceSetVolume, self);
}

static gboolean onLocalVolumeChangedTimeout (gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    pPrivate->nLocalVolumeTimer = 0;

    if (pPrivate->bSendNextLocalVolume)
    {
        pPrivate->bSendNextLocalVolume = FALSE;

        if (pPrivate->pAccountsService != NULL)
        {
            if (pPrivate->nAccountsVolumeTimer != 0)
            {
                g_source_remove (pPrivate->nAccountsVolumeTimer);
                pPrivate->nAccountsVolumeTimer = 0;
            }

            VolumeControlVolume *pCurrentVolume = volumeControlGetVolume (self);
            accountsServiceAccessSetVolume (pPrivate->pAccountsService, pCurrentVolume->fVolume);
        }

        pPrivate->nLocalVolumeTimer = g_timeout_add_seconds (1, onLocalVolumeChangedTimeout, self);
    }

    return G_SOURCE_REMOVE;
}

static void onSetVolumeProperty (VolumeControl *self, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData G_GNUC_UNUSED)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);
    VolumeControlVolume *pVolume = volumeControlGetVolume (self);

    if (pVolume == NULL)
    {
        return;
    }

    gboolean bChanged = pPrivate->fVolume != pVolume->fVolume;
    pPrivate->fVolume = pVolume->fVolume;

    if (!bChanged || pPrivate->pContext == NULL)
    {
        return;
    }

    pa_context_state_t eContextState = pa_context_get_state (pPrivate->pContext);

    if (eContextState != PA_CONTEXT_READY)
    {
        return;
    }

    if (pVolume->eReason != VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE)
    {
        pa_context_get_server_info (pPrivate->pContext, onServerInfoForSetVolume, self);
    }

    if (pVolume->eReason != VOLUME_CONTROL_VOLUME_REASONS_ACCOUNTS_SERVICE_SET && pVolume->eReason != VOLUME_CONTROL_VOLUME_REASONS_VOLUME_WARNING)
    {
        if (pPrivate->pAccountsService != NULL)
        {
            if (pPrivate->nAccountsVolumeTimer != 0)
            {
                g_source_remove (pPrivate->nAccountsVolumeTimer);
                pPrivate->nAccountsVolumeTimer = 0;
            }
        }

        if (pPrivate->nLocalVolumeTimer == 0)
        {
            if (pPrivate->pAccountsService != NULL)
            {
                accountsServiceAccessSetVolume (pPrivate->pAccountsService, pVolume->fVolume);
            }

            pPrivate->nLocalVolumeTimer = g_timeout_add_seconds (1, onLocalVolumeChangedTimeout, self);
        }
        else
        {
            pPrivate->bSendNextLocalVolume = TRUE;
        }
    }
}

static gboolean onAccountsVolumeChangedTimeout (gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);
    pPrivate->nAccountsVolumeTimer = 0;

    if (pPrivate->nLocalVolumeTimer == 0)
    {
        VolumeControlVolume cVolume = {pPrivate->fAccountsVolume, VOLUME_CONTROL_VOLUME_REASONS_ACCOUNTS_SERVICE_SET};
        volumeControlSetVolume (VOLUME_CONTROL (self), &cVolume);
    }
    else
    {
        pPrivate->nAccountsVolumeTimer = g_timeout_add_seconds (1, onAccountsVolumeChangedTimeout, self);
    }

    return G_SOURCE_REMOVE;
}

static void startAccountsVolumeTimer (VolumeControl *self)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    if (pPrivate->nAccountsVolumeTimer == 0)
    {
        if (pPrivate->nLocalVolumeTimer == 0)
        {
            onAccountsVolumeChangedTimeout (self);

            return;
        }

        pPrivate->nAccountsVolumeTimer = g_timeout_add_seconds (1, onAccountsVolumeChangedTimeout, self);
    }
}

static void onAccountsVolumeNotify (GObject *pObject, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);
    gdouble fVolume = accountsServiceAccessGetVolume (ACCOUNTS_SERVICE_ACCESS (pObject));

    if (fVolume >= 0.0 && pPrivate->fAccountsVolume != fVolume)
    {
        pPrivate->fAccountsVolume = fVolume;
        startAccountsVolumeTimer (self);
    }
}

static void onAccountsMuteNotify (GObject *pObject, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData)
{
    VolumeControl *self = VOLUME_CONTROL (pUserData);
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);
    gboolean bMute = accountsServiceAccessGetMute (ACCOUNTS_SERVICE_ACCESS (pObject));
    gboolean bCurrentMute = volumeControlGetMute (self);

    if (bCurrentMute != bMute)
    {
        volumeControlSetMuteInternal (self, bMute);

        if (pPrivate->pContext != NULL)
        {
            pa_context_state_t eContextState = pa_context_get_state (pPrivate->pContext);

            if (eContextState == PA_CONTEXT_READY)
            {
                g_object_set_data (G_OBJECT (self), "target-mute", GINT_TO_POINTER (bMute));
                pa_context_get_sink_info_list (pPrivate->pContext, onSinkListMute, self);
            }
        }

        startAccountsVolumeTimer (self);
    }
}

static void finalize (GObject *pObject)
{
    VolumeControlPulse *self = VOLUME_CONTROL_PULSE (pObject);

    if (self->pPrivate->nReconnectTimer != 0)
    {
        g_source_remove (self->pPrivate->nReconnectTimer);
    }

    if (self->pPrivate->nLocalVolumeTimer != 0)
    {
        g_source_remove (self->pPrivate->nLocalVolumeTimer);
    }

    if (self->pPrivate->nAccountsVolumeTimer != 0)
    {
        g_source_remove (self->pPrivate->nAccountsVolumeTimer);
    }

    if (self->pPrivate->pContext != NULL)
    {
        pa_context_set_state_callback (self->pPrivate->pContext, NULL, NULL);
        pa_context_disconnect (self->pPrivate->pContext);
        pa_context_unref (self->pPrivate->pContext);
        self->pPrivate->pContext = NULL;
    }

    g_clear_object (&self->pPrivate->pAccountsService);

    G_OBJECT_CLASS (volumeControlPulse_parent_class)->finalize (pObject);
}

static void start (VolumeControl *self, pa_glib_mainloop *pLoop, AccountsServiceAccess *pAccountsServiceAccess)
{
    VolumeControlPulsePrivate *pPrivate = volumeControlPulseGetPrivate (self);

    g_signal_connect (self, "notify::volume", G_CALLBACK (onSetVolumeProperty), NULL);
    pPrivate->pLoop = pLoop;

    if (pAccountsServiceAccess != NULL)
    {
        pPrivate->pAccountsService = g_object_ref (pAccountsServiceAccess);
        g_signal_connect (pPrivate->pAccountsService, "notify::volume", G_CALLBACK (onAccountsVolumeNotify), self);
        g_signal_connect (pPrivate->pAccountsService, "notify::mute", G_CALLBACK (onAccountsMuteNotify), self);
    }

    reconnect (self);
}

static void volumeControlPulse_class_init (VolumeControlPulseClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    VolumeControlClass *pSelfClass = VOLUME_CONTROL_CLASS (pClass);
    pObjectClass->finalize = finalize;
    pSelfClass->setMute = setMute;
    pSelfClass->getActiveOutput = getActiveOutput;
    pSelfClass->getMicVolume = getMicVolume;
    pSelfClass->setMicVolume = setMicVolume;
}

static void volumeControlPulse_init (VolumeControlPulse *self)
{
    self->pPrivate = volumeControlPulse_get_instance_private (self);
    self->pPrivate->eActiveOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS;
}

VolumeControl* volumeControlPulse_new (Options *pOptions, pa_glib_mainloop *pLoop, AccountsServiceAccess *pAccountsServiceAccess)
{
    VolumeControl *self = g_object_new (VOLUME_CONTROL_PULSE_TYPE, NULL);

    volumeControlSetOptions (self, pOptions);
    start (self, pLoop, pAccountsServiceAccess);

    return self;
}
