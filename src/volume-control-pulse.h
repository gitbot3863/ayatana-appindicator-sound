#pragma once

#include <pulse/pulseaudio.h>
#include <pulse/glib-mainloop.h>
#include "accounts-service-access.h"
#include "volume-control.h"

G_BEGIN_DECLS

#define VOLUME_CONTROL_PULSE_TYPE (volumeControlPulse_get_type ())
#define VOLUME_CONTROL_PULSE(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_CONTROL_PULSE_TYPE, VolumeControlPulse))

typedef struct
{
    pa_glib_mainloop *pLoop;
    pa_context *pContext;
    AccountsServiceAccess *pAccountsService;
    guint nReconnectTimer;
    guint nLocalVolumeTimer;
    guint nAccountsVolumeTimer;
    gboolean bSendNextLocalVolume;
    gdouble fAccountsVolume;
    gdouble fVolume;
    gdouble fMicVolume;
    VolumeControlActiveOutput eActiveOutput;
    gboolean bExternalMicDetected;
    gboolean bSourceSinkMicActivated;
} VolumeControlPulsePrivate;

typedef struct
{
    VolumeControl cParent;
    VolumeControlPulsePrivate *pPrivate;
} VolumeControlPulse;

typedef struct
{
    VolumeControlClass cParent;
} VolumeControlPulseClass;

GType volumeControlPulse_get_type (void) G_GNUC_CONST;
VolumeControl* volumeControlPulse_new (Options *pOptions, pa_glib_mainloop *pLoop, AccountsServiceAccess *pAccountsServiceAccess);

G_END_DECLS
