#pragma once

#include <gio/gio.h>
#include <pulse/pulseaudio.h>

G_BEGIN_DECLS

#define PULSEAUDIO_MOCK_TYPE (pulseaudioMock_get_type ())
#define PULSEAUDIO_MOCK(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), PULSEAUDIO_MOCK_TYPE, PulseaudioMock))

typedef struct
{
    GObject cParent;
    pa_context_state_t eCurrentState;
    pa_context_notify_cb_t pStateCallback;
    gpointer pStateUserData;
    gboolean bConnected;
    pa_subscription_mask_t eEventMask;
    pa_context_subscribe_cb_t pSubscribeCallback;
    gpointer pSubscribeUserData;
    GMainContext *pMainContext;
} PulseaudioMock;

typedef struct
{
    GObjectClass cParent;
} PulseaudioMockClass;

GType pulseaudioMock_get_type (void) G_GNUC_CONST;
void pulseaudioMockSetDefaultSinkAvailable (gboolean bAvailable);
void pulseaudioMockSetDefaultSinkBluetoothHeadphones (gboolean bEnabled);
gboolean pulseaudioMockEmitServerChanged (void);

G_END_DECLS
