#include "volume-warning-pulse.h"

G_DEFINE_TYPE_WITH_PRIVATE (VolumeWarningPulse, volumeWarningPulse, VOLUME_WARNING_TYPE)

static VolumeWarningPulsePrivate* getPrivate (VolumeWarning *self)
{
    VolumeWarningPulsePrivate *pPrivate = VOLUME_WARNING_PULSE (self)->pPrivate;

    return pPrivate;
}

static void reconnect (VolumeWarning *self);

static gboolean isMultimediaRole (const gchar *sMediaRole)
{
    gboolean bRoleMissing = sMediaRole == NULL || sMediaRole[0] == '\0';
    gboolean bRoleMultimedia = g_strcmp0 (sMediaRole, "multimedia") == 0;
    gboolean bRoleMusic = g_strcmp0 (sMediaRole, "music") == 0;
    gboolean bRoleVideo = g_strcmp0 (sMediaRole, "video") == 0;
    gboolean bRoleGame = g_strcmp0 (sMediaRole, "game") == 0;
    gboolean bRoleAnimation = g_strcmp0 (sMediaRole, "animation") == 0;
    gboolean bIsMultimedia = bRoleMissing || bRoleMultimedia || bRoleMusic || bRoleVideo || bRoleGame || bRoleAnimation;

    return bIsMultimedia;
}

static void clearMultimedia (VolumeWarning *self)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    pPrivate->nMultimediaSinkInputIndex = PA_INVALID_INDEX;
    volumeWarningSetMultimediaActive (VOLUME_WARNING (self), FALSE);
}

static void onSinkInputInfo (pa_context *pContext G_GNUC_UNUSED, const pa_sink_input_info *pInfo, gint nEol, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    if (nEol != 0 || pInfo == NULL)
    {
        return;
    }

    const gchar *sMediaRole = NULL;

    if (pInfo->proplist != NULL)
    {
        sMediaRole = pa_proplist_gets (pInfo->proplist, PA_PROP_MEDIA_ROLE);
    }

    pa_volume_t nStreamVolume = pa_cvolume_max (&pInfo->volume);
    gdouble fStreamVolumeDb = pa_sw_volume_to_dB (nStreamVolume);
    g_debug ("Sink input %u on sink %u: role='%s', corked=%d, stream gain=%.1f dB", pInfo->index, pInfo->sink, sMediaRole != NULL ? sMediaRole : "unknown", pInfo->corked, fStreamVolumeDb);

    gboolean bMultimedia = pInfo->corked == 0 && isMultimediaRole (sMediaRole);

    if (bMultimedia)
    {
        g_debug ("Multimedia sink input %u on sink %u is active", pInfo->index, pInfo->sink);
        pPrivate->nMultimediaSinkInputIndex = pInfo->index;
        volumeWarningSetMultimediaActive (VOLUME_WARNING (self), TRUE);
    }
    else if (pInfo->index == pPrivate->nMultimediaSinkInputIndex)
    {
        clearMultimedia (self);
    }
}

static void updateAllSinkInputs (VolumeWarning *self)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    if (pPrivate->pContext != NULL)
    {
        pa_context_get_sink_input_info_list (pPrivate->pContext, onSinkInputInfo, self);
    }
}

static gboolean onPendingTimeout (gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    pPrivate->nPendingTimer = 0;
    GHashTableIter cIter = {0};
    g_hash_table_iter_init (&cIter, pPrivate->dPendingSinkInputs);
    gpointer pKey = NULL;
    gboolean bHasNext = g_hash_table_iter_next (&cIter, &pKey, NULL);

    while (bHasNext)
    {
        if (pPrivate->pContext != NULL)
        {
            guint nIndex = GPOINTER_TO_UINT (pKey);
            nIndex--;
            pa_context_get_sink_input_info (pPrivate->pContext, nIndex, onSinkInputInfo, self);
        }

        bHasNext = g_hash_table_iter_next (&cIter, &pKey, NULL);
    }

    g_hash_table_remove_all (pPrivate->dPendingSinkInputs);

    return G_SOURCE_REMOVE;
}

static void onSubscription (pa_context *pContext G_GNUC_UNUSED, pa_subscription_event_type_t eType, guint32 nIndex, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);
    pa_subscription_event_type_t eFacility = eType & PA_SUBSCRIPTION_EVENT_FACILITY_MASK;

    if (eFacility != PA_SUBSCRIPTION_EVENT_SINK_INPUT)
    {
        return;
    }

    pa_subscription_event_type_t eKind = eType & PA_SUBSCRIPTION_EVENT_TYPE_MASK;

    if (eKind == PA_SUBSCRIPTION_EVENT_NEW || eKind == PA_SUBSCRIPTION_EVENT_CHANGE)
    {
        g_hash_table_add (pPrivate->dPendingSinkInputs, GUINT_TO_POINTER (nIndex + 1));

        if (pPrivate->nPendingTimer == 0)
        {
            pPrivate->nPendingTimer = g_timeout_add (500, onPendingTimeout, self);
        }
    }
    else if (eKind == PA_SUBSCRIPTION_EVENT_REMOVE && nIndex == pPrivate->nMultimediaSinkInputIndex)
    {
        clearMultimedia (self);
        updateAllSinkInputs (self);
    }
}

static gboolean onReconnectTimeout (gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    pPrivate->nReconnectTimer = 0;
    reconnect (self);

    return G_SOURCE_REMOVE;
}

static void onContextState (pa_context *pContext, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    pa_context_state_t eState = pa_context_get_state (pContext);

    switch (eState)
    {
        case PA_CONTEXT_READY:
        {
            pa_context_set_subscribe_callback (pContext, onSubscription, self);
            pa_context_subscribe (pContext, PA_SUBSCRIPTION_MASK_SINK_INPUT, NULL, NULL);
            updateAllSinkInputs (self);

            break;

        }
        case PA_CONTEXT_FAILED:
        case PA_CONTEXT_TERMINATED:
        {
            if (pPrivate->nReconnectTimer == 0)
            {
                pPrivate->nReconnectTimer = g_timeout_add_seconds (2, onReconnectTimeout, self);
            }

            break;
        }
        default:
        {
            break;
        }
    }
}

static void disconnect (VolumeWarning *self)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    clearMultimedia (self);

    if (pPrivate->pContext != NULL)
    {
        pa_context_set_state_callback (pPrivate->pContext, NULL, NULL);
        pa_context_disconnect (pPrivate->pContext);
        pa_context_unref (pPrivate->pContext);
        pPrivate->pContext = NULL;
    }
}

static void reconnect (VolumeWarning *self)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    disconnect (self);
    pa_proplist *pProperties = pa_proplist_new ();
    pa_mainloop_api *pMainloopApi = pa_glib_mainloop_get_api (pPrivate->pLoop);
    pPrivate->pContext = pa_context_new_with_proplist (pMainloopApi, NULL, pProperties);
    pa_proplist_free (pProperties);

    if (pPrivate->pContext == NULL)
    {
        g_warning ("Unable to create PulseAudio context for volume warning");
        pPrivate->nReconnectTimer = g_timeout_add_seconds (2, onReconnectTimeout, self);

        return;
    }

    pa_context_set_state_callback (pPrivate->pContext, onContextState, self);
    const gchar *sServer = g_getenv ("PULSE_SERVER");
    gint nConnectResult = pa_context_connect (pPrivate->pContext, sServer, PA_CONTEXT_NOFAIL, NULL);

    if (nConnectResult < 0)
    {
        gint nError = pa_context_errno (pPrivate->pContext);
        const gchar *sError = pa_strerror (nError);
        g_warning ("pa_context_connect() failed: %s", sError);
    }
}

static void onVolumeControlChanged (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData)
{
    VolumeWarning *self = VOLUME_WARNING (pUserData);
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);
    gboolean bReady = FALSE;
    g_object_get (pPrivate->pVolumeControl, "ready", &bReady, NULL);

    if (!bReady)
    {
        volumeWarningSetOutputVolume (self, PA_VOLUME_INVALID);

        return;
    }

    VolumeControlVolume *pVolume = volumeControlGetVolume (pPrivate->pVolumeControl);

    if (pVolume == NULL)
    {
        volumeWarningSetOutputVolume (self, PA_VOLUME_INVALID);

        return;
    }

    pa_volume_t nVolume = (pa_volume_t) ((PA_VOLUME_NORM - PA_VOLUME_MUTED) * pVolume->fVolume + PA_VOLUME_MUTED);
    gdouble fVolumeDb = pa_sw_volume_to_dB (nVolume);
    g_debug ("Default output volume for warning: %.1f dB", fVolumeDb);
    volumeWarningSetOutputVolume (self, nVolume);
}

static void setOutputVolume (VolumeWarning *self, pa_volume_t nVolume)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);
    gdouble fVolume = (gdouble) (nVolume - PA_VOLUME_MUTED) / (gdouble) (PA_VOLUME_NORM - PA_VOLUME_MUTED);
    volumeControlSetVolumeClamp (pPrivate->pVolumeControl, fVolume, VOLUME_CONTROL_VOLUME_REASONS_VOLUME_WARNING);
}

static void finalize (GObject *pObject)
{
    VolumeWarningPulse *self = VOLUME_WARNING_PULSE (pObject);
    VolumeWarningPulsePrivate *pPrivate = self->pPrivate;

    if (pPrivate->nReconnectTimer != 0)
    {
        g_source_remove (pPrivate->nReconnectTimer);
    }

    if (pPrivate->nPendingTimer != 0)
    {
        g_source_remove (pPrivate->nPendingTimer);
    }

    disconnect (VOLUME_WARNING (self));

    for (guint nIndex = 0; nIndex < G_N_ELEMENTS (pPrivate->nVolumeControlNotifyIds); nIndex++)
    {
        if (pPrivate->nVolumeControlNotifyIds[nIndex] != 0)
        {
            g_signal_handler_disconnect (pPrivate->pVolumeControl, pPrivate->nVolumeControlNotifyIds[nIndex]);
        }
    }

    g_clear_object (&pPrivate->pVolumeControl);
    g_clear_pointer (&pPrivate->dPendingSinkInputs, g_hash_table_unref);

    G_OBJECT_CLASS (volumeWarningPulse_parent_class)->finalize (pObject);
}

static void start (VolumeWarning *self, VolumeControl *pVolumeControl, pa_glib_mainloop *pLoop)
{
    VolumeWarningPulsePrivate *pPrivate = getPrivate (self);

    pPrivate->pLoop = pLoop;
    pPrivate->pVolumeControl = g_object_ref (pVolumeControl);
    pPrivate->nVolumeControlNotifyIds[0] = g_signal_connect (pVolumeControl, "notify::volume", G_CALLBACK (onVolumeControlChanged), self);
    pPrivate->nVolumeControlNotifyIds[1] = g_signal_connect (pVolumeControl, "notify::ready", G_CALLBACK (onVolumeControlChanged), self);
    onVolumeControlChanged (G_OBJECT (pVolumeControl), NULL, self);
    reconnect (self);
}

static void volumeWarningPulse_class_init (VolumeWarningPulseClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    VolumeWarningClass *pSelfClass = VOLUME_WARNING_CLASS (pClass);
    pObjectClass->finalize = finalize;
    pSelfClass->soundSystemSetOutputVolume = setOutputVolume;
}

static void volumeWarningPulse_init (VolumeWarningPulse *self)
{
    self->pPrivate = volumeWarningPulse_get_instance_private (self);
    self->pPrivate->nMultimediaSinkInputIndex = PA_INVALID_INDEX;
    self->pPrivate->dPendingSinkInputs = g_hash_table_new (g_direct_hash, g_direct_equal);
}

VolumeWarning* volumeWarningPulse_new (Options *pOptions, VolumeControl *pVolumeControl, pa_glib_mainloop *pLoop)
{
    g_return_val_if_fail (IS_OPTIONS (pOptions), NULL);
    g_return_val_if_fail (IS_VOLUME_CONTROL (pVolumeControl), NULL);

    VolumeWarning *self = g_object_new (VOLUME_WARNING_PULSE_TYPE, NULL);

    volumeWarningInitialize (self, pOptions);
    start (self, pVolumeControl, pLoop);

    return self;
}
