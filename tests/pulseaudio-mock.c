#include <pulse/glib-mainloop.h>
#include <math.h>
#include "pulseaudio-mock.h"

G_DEFINE_TYPE (PulseaudioMock, pulseaudioMock, G_TYPE_OBJECT)

typedef enum
{
    PA_MOCK_IDLE_STATE,
    PA_MOCK_IDLE_SERVER_INFO,
    PA_MOCK_IDLE_SINK_INFO,
    PA_MOCK_IDLE_SOURCE_INFO,
    PA_MOCK_IDLE_SOURCE_OUTPUT_INFO,
    PA_MOCK_IDLE_SINK_INPUT_INFO,
    PA_MOCK_IDLE_SINK_INPUT_INFO_LIST,
    PA_MOCK_IDLE_SUCCESS,
    PA_MOCK_IDLE_SUBSCRIBE
} PulseaudioMockIdleType;

typedef union
{
    pa_server_info_cb_t pServerInfo;
    pa_sink_info_cb_t pSinkInfo;
    pa_source_info_cb_t pSourceInfo;
    pa_source_output_info_cb_t pSourceOutputInfo;
    pa_sink_input_info_cb_t pSinkInputInfo;
    pa_context_success_cb_t pSuccess;
    pa_context_subscribe_cb_t pSubscribe;
} PulseaudioMockCallback;

typedef struct
{
    PulseaudioMock *pContext;
    PulseaudioMockIdleType eType;
    PulseaudioMockCallback cCallback;
    gpointer pUserData;
    pa_context_state_t eState;
    pa_subscription_mask_t eMask;
    gboolean bRequireConnected;
} PulseaudioMockIdleData;

struct pa_glib_mainloop
{
    GMainContext *pContext;
};

static GMainContext *m_pMainContext = NULL;
static PulseaudioMock *m_pCurrentContext = NULL;
static pa_mainloop_api m_cMainloopApi = {0};
static gboolean m_bDefaultSinkAvailable = TRUE;
static gboolean m_bDefaultSinkBluetoothHeadphones = FALSE;

static void finalize (GObject *pObject)
{
    PulseaudioMock *self = PULSEAUDIO_MOCK (pObject);

    if (m_pCurrentContext == self)
    {
        m_pCurrentContext = NULL;
    }

    g_clear_pointer (&self->pMainContext, g_main_context_unref);
    G_OBJECT_CLASS (pulseaudioMock_parent_class)->finalize (pObject);
}

static void pulseaudioMock_class_init (PulseaudioMockClass *pClass)
{
    G_OBJECT_CLASS (pClass)->finalize = finalize;
}

static void pulseaudioMock_init (PulseaudioMock *self)
{
    self->eCurrentState = PA_CONTEXT_UNCONNECTED;
    self->eEventMask = PA_SUBSCRIPTION_MASK_NULL;

    if (m_pMainContext != NULL)
    {
        self->pMainContext = g_main_context_ref (m_pMainContext);
    }
    else
    {
        GMainContext *pDefaultContext = g_main_context_default ();
        self->pMainContext = g_main_context_ref (pDefaultContext);
    }
}

static void setState (PulseaudioMock *self, pa_context_state_t eState)
{
    if (self->eCurrentState == eState)
    {
        return;
    }

    self->eCurrentState = eState;
    g_debug ("Dispatching PulseAudio state %d (callback %s)", eState, self->pStateCallback != NULL ? "set" : "unset");

    if (self->pStateCallback != NULL)
    {
        self->pStateCallback ((pa_context *) self, self->pStateUserData);
    }
}

static gboolean onIdleDispatch (gpointer pUserData)
{
    PulseaudioMockIdleData *pIdle = pUserData;
    PulseaudioMock *pContext = pIdle->pContext;
    pa_context *pPaContext = (pa_context *) pContext;

    if (pIdle->bRequireConnected && !pContext->bConnected)
    {
        return G_SOURCE_REMOVE;
    }

    switch (pIdle->eType)
    {
        case PA_MOCK_IDLE_STATE:
        {
            setState (pContext, pIdle->eState);

            break;
        }
        case PA_MOCK_IDLE_SERVER_INFO:
        {
            pa_server_info cInfo = {0};
            cInfo.user_name = "user";
            cInfo.host_name = "host";
            cInfo.server_version = "1.2.3";
            cInfo.server_name = "server";
            cInfo.sample_spec.format = PA_SAMPLE_U8;
            cInfo.sample_spec.rate = 44100;
            cInfo.sample_spec.channels = 1;

            if (m_bDefaultSinkAvailable)
            {
                cInfo.default_sink_name = "default-sink";
            }

            cInfo.default_source_name = "default-source";
            cInfo.cookie = 1234;

            if (pIdle->cCallback.pServerInfo != NULL)
            {
                pIdle->cCallback.pServerInfo (pPaContext, &cInfo, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SINK_INFO:
        {
            pa_sink_port_info cPort = {0};
            pa_sink_info cInfo = {0};
            pa_proplist *pProperties = NULL;
            cPort.name = m_bDefaultSinkBluetoothHeadphones ? "bluetooth-headphones" : "speaker";
            cPort.type = m_bDefaultSinkBluetoothHeadphones ? PA_DEVICE_PORT_TYPE_UNKNOWN : PA_DEVICE_PORT_TYPE_SPEAKER;
            cInfo.name = "default-sink";
            cInfo.index = 0;
            cInfo.description = "Default Sink";
            cInfo.channel_map.channels = 2;
            cInfo.state = PA_SINK_IDLE;
            cInfo.active_port = &cPort;
            pa_cvolume_set (&cInfo.volume, 2, PA_VOLUME_NORM);

            if (m_bDefaultSinkBluetoothHeadphones)
            {
                pProperties = pa_proplist_new ();
                pa_proplist_sets (pProperties, PA_PROP_DEVICE_BUS, "bluetooth");
                cInfo.proplist = pProperties;
            }

            if (pIdle->cCallback.pSinkInfo != NULL)
            {
                pIdle->cCallback.pSinkInfo (pPaContext, &cInfo, 0, pIdle->pUserData);
                pIdle->cCallback.pSinkInfo (pPaContext, NULL, 1, pIdle->pUserData);
            }

            g_clear_pointer (&pProperties, pa_proplist_free);

            break;
        }
        case PA_MOCK_IDLE_SOURCE_INFO:
        {
            pa_source_info cInfo = {0};
            cInfo.name = "default-source";
            pa_cvolume_set (&cInfo.volume, 1, PA_VOLUME_NORM);

            if (pIdle->cCallback.pSourceInfo != NULL)
            {
                pIdle->cCallback.pSourceInfo (pPaContext, &cInfo, 0, pIdle->pUserData);
                pIdle->cCallback.pSourceInfo (pPaContext, NULL, 1, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SOURCE_OUTPUT_INFO:
        {
            pa_source_output_info cInfo = {0};
            cInfo.name = "default source";

            if (pIdle->cCallback.pSourceOutputInfo != NULL)
            {
                pIdle->cCallback.pSourceOutputInfo (pPaContext, &cInfo, 0, pIdle->pUserData);
                pIdle->cCallback.pSourceOutputInfo (pPaContext, NULL, 1, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SINK_INPUT_INFO:
        {
            pa_sink_input_info cInfo = {0};
            pa_cvolume_set (&cInfo.volume, 2, PA_VOLUME_NORM);

            if (pIdle->cCallback.pSinkInputInfo != NULL)
            {
                pIdle->cCallback.pSinkInputInfo (pPaContext, &cInfo, 0, pIdle->pUserData);
                pIdle->cCallback.pSinkInputInfo (pPaContext, NULL, 1, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SINK_INPUT_INFO_LIST:
        {
            pa_sink_input_info cInfo = {0};
            cInfo.name = "default-sink-input";
            cInfo.has_volume = FALSE;

            if (pIdle->cCallback.pSinkInputInfo != NULL)
            {
                pIdle->cCallback.pSinkInputInfo (pPaContext, &cInfo, 0, pIdle->pUserData);
                pIdle->cCallback.pSinkInputInfo (pPaContext, NULL, 1, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SUCCESS:
        {
            if (pIdle->cCallback.pSuccess != NULL)
            {
                pIdle->cCallback.pSuccess (pPaContext, 1, pIdle->pUserData);
            }

            break;
        }
        case PA_MOCK_IDLE_SUBSCRIBE:
        {
            pContext->eEventMask = pIdle->eMask;

            if (pIdle->cCallback.pSuccess != NULL)
            {
                pIdle->cCallback.pSuccess (pPaContext, 1, pIdle->pUserData);
            }

            break;
        }
    }

    return G_SOURCE_REMOVE;
}

static void onIdleDataFree (gpointer pUserData)
{
    PulseaudioMockIdleData *pIdle = pUserData;

    g_object_unref (pIdle->pContext);
    g_free (pIdle);
}

static void schedule (PulseaudioMock *pContext, PulseaudioMockIdleType eType, PulseaudioMockCallback cCallback, gpointer pUserData, gboolean bRequireConnected, pa_context_state_t eState, pa_subscription_mask_t eMask)
{
    PulseaudioMockIdleData *pIdle = g_new0 (PulseaudioMockIdleData, 1);
    GSource *pSource = g_idle_source_new ();

    pIdle->pContext = g_object_ref (pContext);
    pIdle->eType = eType;
    pIdle->cCallback = cCallback;
    pIdle->pUserData = pUserData;
    pIdle->bRequireConnected = bRequireConnected;
    pIdle->eState = eState;
    pIdle->eMask = eMask;

    g_source_set_callback (pSource, onIdleDispatch, pIdle, onIdleDataFree);
    g_source_attach (pSource, pContext->pMainContext);
    g_source_unref (pSource);
}

static pa_operation* operationNew (void)
{
    GObject *pOperation = g_object_new (G_TYPE_OBJECT, NULL);

    return (pa_operation *) pOperation;
}

pa_context* __wrap_pa_context_new_with_proplist (pa_mainloop_api *pMainloop G_GNUC_UNUSED, const char *sName G_GNUC_UNUSED, pa_proplist *pProplist G_GNUC_UNUSED)
{
    g_debug ("Creating mocked PulseAudio context");
    PulseaudioMock *pContext = g_object_new (PULSEAUDIO_MOCK_TYPE, NULL);
    m_pCurrentContext = pContext;

    return (pa_context *) pContext;
}

void __wrap_pa_context_unref (pa_context *pContext)
{
    g_object_unref (pContext);
}

pa_context* pa_context_ref (pa_context *pContext)
{
    g_object_ref (pContext);

    return pContext;
}

int __wrap_pa_context_connect (pa_context *pPaContext, const char *sServer G_GNUC_UNUSED, pa_context_flags_t eFlags G_GNUC_UNUSED, const pa_spawn_api *pApi G_GNUC_UNUSED)
{
    PulseaudioMock *pContext = (PulseaudioMock *) pPaContext;
    PulseaudioMockCallback cCallback = {0};
    pContext->bConnected = TRUE;
    g_debug ("Mock pa_context_connect called for %p", (gpointer) pContext);
    schedule (pContext, PA_MOCK_IDLE_STATE, cCallback, NULL, FALSE, PA_CONTEXT_READY, PA_SUBSCRIPTION_MASK_NULL);

    return 0;
}

void __wrap_pa_context_disconnect (pa_context *pPaContext)
{
    PulseaudioMock *pContext = (PulseaudioMock *) pPaContext;
    PulseaudioMockCallback cCallback = {0};

    pContext->bConnected = FALSE;
    schedule (pContext, PA_MOCK_IDLE_STATE, cCallback, NULL, FALSE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
}

int __wrap_pa_context_errno (pa_context *pContext G_GNUC_UNUSED)
{
    return 0;
}

void __wrap_pa_context_set_state_callback (pa_context *pPaContext, pa_context_notify_cb_t pCallback, void *pUserData)
{
    PulseaudioMock *pContext = (PulseaudioMock *) pPaContext;

    g_debug ("Mock state callback %s for %p", pCallback != NULL ? "registered" : "cleared", (gpointer) pContext);
    pContext->pStateCallback = pCallback;
    pContext->pStateUserData = pUserData;
}

pa_context_state_t __wrap_pa_context_get_state (pa_context *pPaContext)
{
    pa_context_state_t eState = ((PulseaudioMock *) pPaContext)->eCurrentState;

    return eState;
}

pa_operation* __wrap_pa_context_get_server_info (pa_context *pPaContext, pa_server_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pServerInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SERVER_INFO, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_get_sink_info_by_name (pa_context *pPaContext, const char *sName G_GNUC_UNUSED, pa_sink_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSinkInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SINK_INFO, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_get_sink_info_list (pa_context *pPaContext, pa_sink_info_cb_t pCallback, void *pUserData)
{
    pa_operation *pOperation = __wrap_pa_context_get_sink_info_by_name (pPaContext, "default-sink", pCallback, pUserData);

    return pOperation;
}

pa_operation* __wrap_pa_context_get_sink_input_info (pa_context *pPaContext, uint32_t nIndex G_GNUC_UNUSED, pa_sink_input_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSinkInputInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SINK_INPUT_INFO, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_get_sink_input_info_list (pa_context *pPaContext, pa_sink_input_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSinkInputInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SINK_INPUT_INFO_LIST, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_get_source_info_by_name (pa_context *pPaContext, const char *sName G_GNUC_UNUSED, pa_source_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSourceInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SOURCE_INFO, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_get_source_output_info (pa_context *pPaContext, uint32_t nIndex G_GNUC_UNUSED, pa_source_output_info_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSourceOutputInfo = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SOURCE_OUTPUT_INFO, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_set_sink_mute_by_index (pa_context *pPaContext, uint32_t nIndex G_GNUC_UNUSED, int nMute G_GNUC_UNUSED, pa_context_success_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSuccess = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SUCCESS, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_set_sink_volume_by_index (pa_context *pPaContext, uint32_t nIndex G_GNUC_UNUSED, const pa_cvolume *pVolume G_GNUC_UNUSED, pa_context_success_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSuccess = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SUCCESS, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_set_source_volume_by_name (pa_context *pPaContext, const char *sName G_GNUC_UNUSED, const pa_cvolume *pVolume G_GNUC_UNUSED, pa_context_success_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSuccess = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SUCCESS, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, PA_SUBSCRIPTION_MASK_NULL);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

pa_operation* __wrap_pa_context_set_sink_input_volume (pa_context *pPaContext, uint32_t nIndex G_GNUC_UNUSED, const pa_cvolume *pVolume G_GNUC_UNUSED, pa_context_success_cb_t pCallback, void *pUserData)
{
    pa_operation *pOperation = __wrap_pa_context_set_sink_volume_by_index (pPaContext, 0, pVolume, pCallback, pUserData);

    return pOperation;
}

pa_operation* __wrap_pa_context_subscribe (pa_context *pPaContext, pa_subscription_mask_t eMask, pa_context_success_cb_t pCallback, void *pUserData)
{
    PulseaudioMockCallback cCallback = {0};
    cCallback.pSuccess = pCallback;
    schedule ((PulseaudioMock *) pPaContext, PA_MOCK_IDLE_SUBSCRIBE, cCallback, pUserData, TRUE, PA_CONTEXT_UNCONNECTED, eMask);
    pa_operation *pOperation = operationNew ();

    return pOperation;
}

void __wrap_pa_context_set_subscribe_callback (pa_context *pPaContext, pa_context_subscribe_cb_t pCallback, void *pUserData)
{
    PulseaudioMock *pContext = (PulseaudioMock *) pPaContext;
    pContext->pSubscribeCallback = pCallback;
    pContext->pSubscribeUserData = pUserData;
}

pa_mainloop_api* pa_glib_mainloop_get_api (pa_glib_mainloop *pLoop G_GNUC_UNUSED)
{
    return &m_cMainloopApi;
}

pa_glib_mainloop* pa_glib_mainloop_new (GMainContext *pContext)
{
    pa_glib_mainloop *pLoop = g_new0 (pa_glib_mainloop, 1);

    if (pContext != NULL)
    {
        pLoop->pContext = g_main_context_ref (pContext);
    }
    else
    {
        GMainContext *pDefaultContext = g_main_context_default ();
        pLoop->pContext = g_main_context_ref (pDefaultContext);
    }

    g_clear_pointer (&m_pMainContext, g_main_context_unref);
    m_pMainContext = g_main_context_ref (pLoop->pContext);

    return pLoop;
}

void pa_glib_mainloop_free (pa_glib_mainloop *pLoop)
{
    g_return_if_fail (pLoop != NULL);

    if (m_pMainContext == pLoop->pContext)
    {
        g_clear_pointer (&m_pMainContext, g_main_context_unref);
    }

    g_clear_pointer (&pLoop->pContext, g_main_context_unref);
    g_free (pLoop);
}

void pa_operation_unref (pa_operation *pOperation)
{
    if (pOperation != NULL)
    {
        g_object_unref (pOperation);
    }
}

pa_proplist* __wrap_pa_proplist_new (void)
{
    GHashTable *dProplist = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);

    return (pa_proplist *) dProplist;
}

void __wrap_pa_proplist_free (pa_proplist *pProplist)
{
    if (pProplist != NULL)
    {
        g_hash_table_destroy ((GHashTable *) pProplist);
    }
}

const char* pa_proplist_gets (const pa_proplist *pProplist, const char *sKey)
{
    g_return_val_if_fail (pProplist != NULL, NULL);
    g_return_val_if_fail (sKey != NULL, NULL);

    const char *sValue = g_hash_table_lookup ((GHashTable *) pProplist, sKey);

    return sValue;
}

int pa_proplist_sets (pa_proplist *pProplist, const char *sKey, const char *sValue)
{
    g_return_val_if_fail (pProplist != NULL, -1);
    g_return_val_if_fail (sKey != NULL, -1);
    g_return_val_if_fail (sValue != NULL, -1);

    gchar *sKeyCopy = g_strdup (sKey);
    gchar *sValueCopy = g_strdup (sValue);
    g_hash_table_replace ((GHashTable *) pProplist, sKeyCopy, sValueCopy);

    return 0;
}

const char* pa_strerror (int nError G_GNUC_UNUSED)
{
    return "This is error text";
}

pa_volume_t pa_sw_volume_from_dB (double fVolume)
{
    gdouble fLinear = pow (10.0, fVolume / 20.0);
    gdouble fRoot = cbrt (fLinear);
    gdouble fScaled = fRoot * PA_VOLUME_NORM;
    pa_volume_t nCalculated = (pa_volume_t) lround (fScaled);

    return CLAMP (nCalculated, PA_VOLUME_MUTED, PA_VOLUME_MAX);
}

pa_cvolume* pa_cvolume_init (pa_cvolume *pVolume)
{
    g_return_val_if_fail (pVolume != NULL, NULL);

    pVolume->channels = 0;

    for (guint nIndex = 0; nIndex < PA_CHANNELS_MAX; nIndex++)
    {
        pVolume->values[nIndex] = PA_VOLUME_INVALID;
    }

    return pVolume;
}

pa_cvolume* pa_cvolume_set (pa_cvolume *pVolume, unsigned nChannels, pa_volume_t nValue)
{
    g_return_val_if_fail (pVolume != NULL, NULL);
    g_return_val_if_fail (nChannels > 0 && nChannels <= PA_CHANNELS_MAX, NULL);

    pVolume->channels = nChannels;

    for (guint nIndex = 0; nIndex < nChannels; nIndex++)
    {
        pVolume->values[nIndex] = CLAMP (nValue, PA_VOLUME_MUTED, PA_VOLUME_MAX);
    }

    return pVolume;
}

pa_volume_t pa_cvolume_max (const pa_cvolume *pVolume)
{
    g_return_val_if_fail (pVolume != NULL, PA_VOLUME_MUTED);
    pa_volume_t nMax = PA_VOLUME_MUTED;

    for (guint nIndex = 0; nIndex < pVolume->channels; nIndex++)
    {
        nMax = MAX (nMax, pVolume->values[nIndex]);
    }

    return nMax;
}

pa_cvolume* pa_cvolume_scale (pa_cvolume *pVolume, pa_volume_t nMax)
{
    g_return_val_if_fail (pVolume != NULL, NULL);
    pa_volume_t nOriginalMax = pa_cvolume_max (pVolume);

    if (nOriginalMax <= PA_VOLUME_MUTED)
    {
        pa_cvolume *pResult = pa_cvolume_set (pVolume, pVolume->channels, nMax);

        return pResult;
    }

    for (guint nIndex = 0; nIndex < pVolume->channels; nIndex++)
    {
        pa_volume_t nCalculated = (pVolume->values[nIndex] * nMax) / nOriginalMax;
        pVolume->values[nIndex] = CLAMP (nCalculated, PA_VOLUME_MUTED, PA_VOLUME_MAX);
    }

    return pVolume;
}

void pulseaudioMockSetDefaultSinkAvailable (gboolean bAvailable)
{
    m_bDefaultSinkAvailable = bAvailable;
}

void pulseaudioMockSetDefaultSinkBluetoothHeadphones (gboolean bEnabled)
{
    m_bDefaultSinkBluetoothHeadphones = bEnabled;
}

gboolean pulseaudioMockEmitServerChanged (void)
{
    if (m_pCurrentContext == NULL || m_pCurrentContext->pSubscribeCallback == NULL || (m_pCurrentContext->eEventMask & PA_SUBSCRIPTION_MASK_SERVER) == 0)
    {
        return FALSE;
    }

    m_pCurrentContext->pSubscribeCallback ((pa_context *) m_pCurrentContext, PA_SUBSCRIPTION_EVENT_CHANGE | PA_SUBSCRIPTION_EVENT_SERVER, 0, m_pCurrentContext->pSubscribeUserData);

    return TRUE;
}
