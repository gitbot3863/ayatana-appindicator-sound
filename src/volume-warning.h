#pragma once

#include <pulse/pulseaudio.h>
#include "options.h"
#include "notification.h"

G_BEGIN_DECLS

#define VOLUME_WARNING_TYPE (volumeWarning_get_type ())
#define VOLUME_WARNING(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_WARNING_TYPE, VolumeWarning))
#define IS_VOLUME_WARNING(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), VOLUME_WARNING_TYPE))
#define VOLUME_WARNING_CLASS(pClass) (G_TYPE_CHECK_CLASS_CAST ((pClass), VOLUME_WARNING_TYPE, VolumeWarningClass))
#define VOLUME_WARNING_GET_CLASS(pObject) (G_TYPE_INSTANCE_GET_CLASS ((pObject), VOLUME_WARNING_TYPE, VolumeWarningClass))

typedef enum
{
    VOLUME_WARNING_KEY_VOLUME_UP,
    VOLUME_WARNING_KEY_VOLUME_DOWN
} VolumeWarningKey;

typedef struct
{
    Options *pOptions;
    Notification *pNotification;
    gboolean bHeadphonesActive;
    gboolean bActive;
    gboolean bHighVolume;
    gboolean bApproved;
    gboolean bLimited;
    gboolean bMultimediaActive;
    pa_volume_t nOutputVolume;
    pa_volume_t nOkVolume;
    guint nApprovedTimer;
    gint64 nApprovedUntil;
    gulong nSelfNotifyIds[4];
    gulong nOptionsNotifyIds[2];
    gulong nResponseId;
    gboolean bInitialized;
} VolumeWarningPrivate;

typedef struct
{
    GObject cParent;
    VolumeWarningPrivate *pPrivate;
} VolumeWarning;

typedef struct
{
    GObjectClass cParent;
    void (*soundSystemSetOutputVolume) (VolumeWarning *self, pa_volume_t nVolume);
} VolumeWarningClass;

GType volumeWarning_get_type (void) G_GNUC_CONST;
void volumeWarningInitialize (VolumeWarning *self, Options *pOptions);
void volumeWarningUserKeypress (VolumeWarning *self, VolumeWarningKey eKey);
gboolean volumeWarningGetHighVolume (VolumeWarning *self);
gboolean volumeWarningGetLimited (VolumeWarning *self);
void volumeWarningSetHeadphonesActive (VolumeWarning *self, gboolean bActive);
gboolean volumeWarningGetApproved (VolumeWarning *self);
void volumeWarningSetApproved (VolumeWarning *self, gboolean bApproved);
void volumeWarningSetMultimediaActive (VolumeWarning *self, gboolean bActive);
void volumeWarningSetOutputVolume (VolumeWarning *self, pa_volume_t nVolume);
gboolean volumeWarningCheckRequestedVolume (VolumeWarning *self, gdouble fVolume);
gboolean volumeWarningGetActive (VolumeWarning *self);
void volumeWarningSetHighVolume (VolumeWarning *self, gboolean bHighVolume);

G_END_DECLS
