#pragma once

#include "media-player.h"
#include <gio/gdesktopappinfo.h>

G_BEGIN_DECLS

#define MEDIA_PLAYER_MPRIS_TYPE (mediaPlayerMpris_get_type ())
#define MEDIA_PLAYER_MPRIS(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), MEDIA_PLAYER_MPRIS_TYPE, MediaPlayerMpris))
#define IS_MEDIA_PLAYER_MPRIS(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), MEDIA_PLAYER_MPRIS_TYPE))

typedef struct
{
    GDesktopAppInfo *pAppInfo;
    GDBusProxy *pRootProxy;
    GDBusProxy *pPlayerProxy;
    GDBusProxy *pPlaylistsProxy;
    gchar *sBusName;
    gboolean bPlayWhenAttached;
    GPtrArray *lPlaylists;
    guint nPlaylistTimeoutId;
    guint nPlayTimeoutId;
    guint64 nGeneration;
} MediaPlayerMprisPrivate;

typedef struct
{
    MediaPlayer cParent;
    MediaPlayerMprisPrivate *pPrivate;
} MediaPlayerMpris;

typedef struct
{
    MediaPlayerClass cParent;
} MediaPlayerMprisClass;

GType mediaPlayerMpris_get_type (void) G_GNUC_CONST;
MediaPlayer* mediaPlayerMpris_new (GDesktopAppInfo *pAppInfo);
gboolean mediaPlayerMprisIsAttached (MediaPlayer *self);
void mediaPlayerMprisAttach (MediaPlayer *self, GDBusProxy *pRootProxy, const gchar *sBusName);
void mediaPlayerMprisDetach (MediaPlayer *self);

G_END_DECLS
