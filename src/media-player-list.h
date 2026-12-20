#pragma once

#include "media-player.h"

G_BEGIN_DECLS

#define MEDIA_PLAYER_LIST_TYPE (mediaPlayerList_get_type ())
#define MEDIA_PLAYER_LIST(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), MEDIA_PLAYER_LIST_TYPE, MediaPlayerList))
#define IS_MEDIA_PLAYER_LIST(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), MEDIA_PLAYER_LIST_TYPE))

typedef struct
{
    GPtrArray *lPlayers;
    GHashTable *dPlayers;
    GHashTable *dBusNames;
    GSettings *pSettings;
    guint nWatcherId;
} MediaPlayerListPrivate;

typedef struct
{
    GObject cParent;
    MediaPlayerListPrivate *pPrivate;
} MediaPlayerList;

typedef struct
{
    GObjectClass cParent;
} MediaPlayerListClass;

GType mediaPlayerList_get_type (void) G_GNUC_CONST;
MediaPlayerList* mediaPlayerList_new (void);
void mediaPlayerListAdd (MediaPlayerList *self, MediaPlayer *pPlayer);
void mediaPlayerListRemove (MediaPlayerList *self, MediaPlayer *pPlayer);
GPtrArray* mediaPlayerListGetPlayers (MediaPlayerList *self);

G_END_DECLS
