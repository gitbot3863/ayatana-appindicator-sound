#pragma once

#include <pulse/glib-mainloop.h>
#include "volume-warning.h"
#include "volume-control.h"

G_BEGIN_DECLS

#define VOLUME_WARNING_PULSE_TYPE (volumeWarningPulse_get_type ())
#define VOLUME_WARNING_PULSE(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_WARNING_PULSE_TYPE, VolumeWarningPulse))

typedef struct
{
    pa_glib_mainloop *pLoop;
    pa_context *pContext;
    guint nReconnectTimer;
    guint nPendingTimer;
    GHashTable *dPendingSinkInputs;
    VolumeControl *pVolumeControl;
    gulong nVolumeControlNotifyIds[2];
    guint32 nMultimediaSinkInputIndex;
} VolumeWarningPulsePrivate;

typedef struct
{
    VolumeWarning cParent;
    VolumeWarningPulsePrivate *pPrivate;
} VolumeWarningPulse;

typedef struct
{
    VolumeWarningClass cParent;
} VolumeWarningPulseClass;

GType volumeWarningPulse_get_type (void) G_GNUC_CONST;
VolumeWarning* volumeWarningPulse_new (Options *pOptions, VolumeControl *pVolumeControl, pa_glib_mainloop *pLoop);

G_END_DECLS
