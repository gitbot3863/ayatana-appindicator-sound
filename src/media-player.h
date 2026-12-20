#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define MEDIA_PLAYER_TYPE (mediaPlayer_get_type ())
#define MEDIA_PLAYER(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), MEDIA_PLAYER_TYPE, MediaPlayer))
#define MEDIA_PLAYER_CLASS(pClass) (G_TYPE_CHECK_CLASS_CAST ((pClass), MEDIA_PLAYER_TYPE, MediaPlayerClass))
#define MEDIA_PLAYER_GET_CLASS(pObject) (G_TYPE_INSTANCE_GET_CLASS ((pObject), MEDIA_PLAYER_TYPE, MediaPlayerClass))

typedef struct
{
    gchar *sArtist;
    gchar *sTitle;
    gchar *sAlbum;
    gchar *sArtUrl;
} MediaPlayerTrack;

typedef struct
{
    gchar *sId;
    gchar *sName;
    gchar *sState;
    gchar *sDBusName;
    GIcon *pIcon;
    gboolean bIsRunning;
    gboolean bCanRaise;
    gboolean bCanDoNext;
    gboolean bCanDoPrev;
    gboolean bCanDoPlay;
    MediaPlayerTrack cCurrentTrack;
    gboolean bHasCurrentTrack;
} MediaPlayerPrivate;

typedef struct
{
    GObject cParent;
    MediaPlayerPrivate *pPrivate;
} MediaPlayer;

typedef struct
{
    GObjectClass cParent;
    void (*activate) (MediaPlayer *self);
    void (*playPause) (MediaPlayer *self);
    void (*next) (MediaPlayer *self);
    void (*previous) (MediaPlayer *self);
    guint (*getNumPlaylists) (MediaPlayer *self);
    const gchar *(*getPlaylistId) (MediaPlayer *self, gint nIndex);
    const gchar *(*getPlaylistName) (MediaPlayer *self, gint nIndex);
    void (*activatePlaylistByName) (MediaPlayer *self, const gchar *sPlaylist);
} MediaPlayerClass;

GType mediaPlayer_get_type (void) G_GNUC_CONST;
const gchar* mediaPlayerGetId (MediaPlayer *self);
const gchar* mediaPlayerGetName (MediaPlayer *self);
const gchar* mediaPlayerGetState (MediaPlayer *self);
void mediaPlayerSetState (MediaPlayer *self, const gchar *sState);
GIcon* mediaPlayerGetIcon (MediaPlayer *self);
const gchar* mediaPlayerGetDbusName (MediaPlayer *self);
gboolean mediaPlayerGetIsRunning (MediaPlayer *self);
gboolean mediaPlayerGetCanRaise (MediaPlayer *self);
gboolean mediaPlayerGetCanDoNext (MediaPlayer *self);
gboolean mediaPlayerGetCanDoPrev (MediaPlayer *self);
gboolean mediaPlayerGetCanDoPlay (MediaPlayer *self);
MediaPlayerTrack* mediaPlayerGetCurrentTrack (MediaPlayer *self);
void mediaPlayerSetCurrentTrack (MediaPlayer *self, const MediaPlayerTrack *pTrack);
void mediaPlayerActivate (MediaPlayer *self);
void mediaPlayerPlayPause (MediaPlayer *self);
void mediaPlayerNext (MediaPlayer *self);
void mediaPlayerPrevious (MediaPlayer *self);
guint mediaPlayerGetNumPlaylists (MediaPlayer *self);
const gchar* mediaPlayerGetPlaylistId (MediaPlayer *self, gint nIndex);
const gchar* mediaPlayerGetPlaylistName (MediaPlayer *self, gint nIndex);
void mediaPlayerActivatePlaylistByName (MediaPlayer *self, const gchar *sPlaylist);
void mediaPlayerSetIdentity (MediaPlayer *self, const gchar *sId, const gchar *sName, GIcon *pIcon);
void mediaPlayerSetRunning (MediaPlayer *self, gboolean bRunning, const gchar *sBusName);
void mediaPlayerSetCanRaise (MediaPlayer *self, gboolean bCanRaise);
void mediaPlayerSetCapabilities (MediaPlayer *self, gboolean bCanPlay, gboolean bCanNext, gboolean bCanPrevious);
void mediaPlayerEmitPlaylistsChanged (MediaPlayer *self);

G_END_DECLS
