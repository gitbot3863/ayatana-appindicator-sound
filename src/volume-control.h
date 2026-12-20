#pragma once

#include "options.h"

G_BEGIN_DECLS

#define VOLUME_CONTROL_TYPE (volumeControl_get_type ())
#define VOLUME_CONTROL(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_CONTROL_TYPE, VolumeControl))
#define IS_VOLUME_CONTROL(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), VOLUME_CONTROL_TYPE))
#define VOLUME_CONTROL_CLASS(pClass) (G_TYPE_CHECK_CLASS_CAST ((pClass), VOLUME_CONTROL_TYPE, VolumeControlClass))
#define VOLUME_CONTROL_GET_CLASS(pObject) (G_TYPE_INSTANCE_GET_CLASS ((pObject), VOLUME_CONTROL_TYPE, VolumeControlClass))

typedef enum
{
    VOLUME_CONTROL_VOLUME_REASONS_PULSE_CHANGE,
    VOLUME_CONTROL_VOLUME_REASONS_ACCOUNTS_SERVICE_SET,
    VOLUME_CONTROL_VOLUME_REASONS_DEVICE_OUTPUT_CHANGE,
    VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS,
    VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER,
    VOLUME_CONTROL_VOLUME_REASONS_VOLUME_WARNING
} VolumeControlVolumeReasons;

typedef enum
{
    VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS,
    VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES,
    VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES,
    VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_SPEAKER,
    VOLUME_CONTROL_ACTIVE_OUTPUT_USB_SPEAKER,
    VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES,
    VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_SPEAKER,
    VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES
} VolumeControlActiveOutput;

typedef struct
{
    gdouble fVolume;
    VolumeControlVolumeReasons eReason;
} VolumeControlVolume;

typedef struct
{
    Options *pOptions;
    gboolean bReady;
    gboolean bActiveMic;
    gboolean bMute;
    gboolean bIsPlaying;
    VolumeControlVolume cVolume;
} VolumeControlPrivate;

typedef struct
{
    GObject cParent;
    VolumeControlPrivate *pPrivate;
} VolumeControl;

typedef struct
{
    GObjectClass cParent;
    void (*setMute) (VolumeControl *self, gboolean bMute);
    gboolean (*getMute) (VolumeControl *self);
    VolumeControlActiveOutput (*getActiveOutput) (VolumeControl *self);
    gdouble (*getMicVolume) (VolumeControl *self);
    void (*setMicVolume) (VolumeControl *self, gdouble fVolume);
} VolumeControlClass;

GType volumeControl_get_type (void) G_GNUC_CONST;
void volumeControlSetMute (VolumeControl *self, gboolean bMute);
void volumeControlSetOptions (VolumeControl *self, Options *pOptions);
void volumeControlSetMuteInternal (VolumeControl *self, gboolean bMute);
void volumeControlEmitActiveOutputChanged (VolumeControl *self, VolumeControlActiveOutput eOutput);
gboolean volumeControlGetMute (VolumeControl *self);
gboolean volumeControlGetActiveMic (VolumeControl *self);
void volumeControlSetActiveMic (VolumeControl *self, gboolean bActive);
gboolean volumeControlGetIsPlaying (VolumeControl *self);
VolumeControlVolume* volumeControlGetVolume (VolumeControl *self);
void volumeControlSetVolume (VolumeControl *self, const VolumeControlVolume *pVolume);
gdouble volumeControlGetMicVolume (VolumeControl *self);
void volumeControlSetMicVolume (VolumeControl *self, gdouble fVolume);
VolumeControlActiveOutput volumeControlGetActiveOutput (VolumeControl *self);
void volumeControlSetVolumeClamp (VolumeControl *self, gdouble fVolume, VolumeControlVolumeReasons eReason);

G_END_DECLS
