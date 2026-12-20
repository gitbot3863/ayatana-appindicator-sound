#pragma once

#include <ayatana-appindicator.h>
#include "media-player-list.h"
#include "volume-control-pulse.h"
#include "volume-warning-pulse.h"
#include "notification.h"

G_BEGIN_DECLS

#define INDICATOR_SOUND_TYPE (indicatorSound_get_type ())
#define INDICATOR_SOUND(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), INDICATOR_SOUND_TYPE, IndicatorSound))
#define IS_INDICATOR_SOUND(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), INDICATOR_SOUND_TYPE))

typedef struct
{
    AppIndicator *pIndicator;
    GMenu *pMenu;
    GMenu *pVolumeSection;
    GHashTable *pPlayerMenuHandlers;
    GSimpleActionGroup *pActions;
    MediaPlayerList *pPlayers;
    VolumeControl *pVolumeControl;
    Options *pOptions;
    VolumeWarning *pVolumeWarning;
    Notification *pNotification;
    pa_glib_mainloop *pPulseMainloop;
    guint nPlayerActionUpdateId;
    guint nSoundWasBlockedTimeoutId;
    guint64 nVolumeSyncNumber;
    gboolean bMuteBlocksSound;
    gboolean bNotifyInitialized;
    gboolean bDependenciesInitialized;
    gboolean bGreeter;
    gboolean bMicVolumeShown;
    gulong nActiveOutputHandler;
    gulong nPlayersAddedHandler;
    gulong nPlayersRemovedHandler;
} IndicatorSoundPrivate;

typedef struct
{
    GObject cParent;
    IndicatorSoundPrivate *pPrivate;
} IndicatorSound;

typedef struct
{
    GObjectClass cParent;
} IndicatorSoundClass;

GType indicatorSound_get_type (void) G_GNUC_CONST;
IndicatorSound* indicatorSound_new (void);
void indicatorSoundStart (IndicatorSound *self);
void indicatorSoundSetDependencies (IndicatorSound *self, MediaPlayerList *pPlayerList, VolumeControl *pVolumeControl, Options *pOptions, VolumeWarning *pVolumeWarning);
GMenuModel* indicatorSoundGetMenu (IndicatorSound *self);
GActionGroup* indicatorSoundGetActions (IndicatorSound *self);

G_END_DECLS
