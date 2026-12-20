#include "media-player.h"

G_DEFINE_TYPE_WITH_PRIVATE (MediaPlayer, mediaPlayer, G_TYPE_OBJECT)

enum
{
    PLAYER_PROP_0,
    PLAYER_PROP_ID,
    PLAYER_PROP_NAME,
    PLAYER_PROP_STATE,
    PLAYER_PROP_ICON,
    PLAYER_PROP_DBUS_NAME,
    PLAYER_PROP_IS_RUNNING,
    PLAYER_PROP_CAN_RAISE,
    PLAYER_PROP_CAN_DO_NEXT,
    PLAYER_PROP_CAN_DO_PREV,
    PLAYER_PROP_CAN_DO_PLAY,
    PLAYER_PROP_CURRENT_TRACK,
    PLAYER_PROP_LAST
};

enum
{
    PLAYER_SIGNAL_PLAYLISTS_CHANGED,
    PLAYER_SIGNAL_LAST
};

static GParamSpec *m_lProperties[PLAYER_PROP_LAST];
static guint m_lSignals[PLAYER_SIGNAL_LAST];

static void getProperty (GObject *pObject, guint nProperty, GValue *pValue, GParamSpec *pSpec)
{
    MediaPlayer *self = MEDIA_PLAYER (pObject);

    switch (nProperty)
    {
        case PLAYER_PROP_ID:
        {
            g_value_set_string (pValue, self->pPrivate->sId);

            break;
        }
        case PLAYER_PROP_NAME:
        {
            g_value_set_string (pValue, self->pPrivate->sName);

            break;
        }
        case PLAYER_PROP_STATE:
        {
            g_value_set_string (pValue, self->pPrivate->sState);

            break;
        }
        case PLAYER_PROP_ICON:
        {
            g_value_set_object (pValue, self->pPrivate->pIcon);

            break;
        }
        case PLAYER_PROP_DBUS_NAME:
        {
            g_value_set_string (pValue, self->pPrivate->sDBusName);

            break;
        }
        case PLAYER_PROP_IS_RUNNING:
        {
            g_value_set_boolean (pValue, self->pPrivate->bIsRunning);

            break;
        }
        case PLAYER_PROP_CAN_RAISE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bCanRaise);

            break;
        }
        case PLAYER_PROP_CAN_DO_NEXT:
        {
            g_value_set_boolean (pValue, self->pPrivate->bCanDoNext);

            break;
        }
        case PLAYER_PROP_CAN_DO_PREV:
        {
            g_value_set_boolean (pValue, self->pPrivate->bCanDoPrev);

            break;
        }
        case PLAYER_PROP_CAN_DO_PLAY:
        {
            g_value_set_boolean (pValue, self->pPrivate->bCanDoPlay);

            break;
        }
        case PLAYER_PROP_CURRENT_TRACK:
        {
            g_value_set_pointer (pValue, self->pPrivate->bHasCurrentTrack ? &self->pPrivate->cCurrentTrack : NULL);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (pObject, nProperty, pSpec);

            break;
        }
    }
}

static void setProperty (GObject *pObject, guint nProperty, const GValue *pValue, GParamSpec *pSpec)
{
    MediaPlayer *self = MEDIA_PLAYER (pObject);

    switch (nProperty)
    {
        case PLAYER_PROP_ID:
        {
            g_free (self->pPrivate->sId);
            self->pPrivate->sId = g_value_dup_string (pValue);

            break;
        }
        case PLAYER_PROP_NAME:
        {
            g_free (self->pPrivate->sName);
            self->pPrivate->sName = g_value_dup_string (pValue);

            break;
        }
        case PLAYER_PROP_STATE:
        {
            const gchar *sState = g_value_get_string (pValue);
            gint nStateComp = g_strcmp0 (self->pPrivate->sState, sState);

            if (nStateComp != 0)
            {
                g_free (self->pPrivate->sState);
                self->pPrivate->sState = g_strdup (sState);
            }

            break;
        }
        case PLAYER_PROP_ICON:
        {
            GIcon *pIcon = g_value_get_object (pValue);
            g_set_object (&self->pPrivate->pIcon, pIcon);

            break;
        }
        case PLAYER_PROP_DBUS_NAME:
        {
            g_free (self->pPrivate->sDBusName);
            self->pPrivate->sDBusName = g_value_dup_string (pValue);

            break;
        }
        case PLAYER_PROP_IS_RUNNING:
        {
            self->pPrivate->bIsRunning = g_value_get_boolean (pValue);

            break;
        }
        case PLAYER_PROP_CAN_RAISE:
        {
            self->pPrivate->bCanRaise = g_value_get_boolean (pValue);

            break;
        }
        case PLAYER_PROP_CAN_DO_NEXT:
        {
            self->pPrivate->bCanDoNext = g_value_get_boolean (pValue);

            break;
        }
        case PLAYER_PROP_CAN_DO_PREV:
        {
            self->pPrivate->bCanDoPrev = g_value_get_boolean (pValue);

            break;
        }
        case PLAYER_PROP_CAN_DO_PLAY:
        {
            self->pPrivate->bCanDoPlay = g_value_get_boolean (pValue);

            break;
        }
        case PLAYER_PROP_CURRENT_TRACK:
        {
            const MediaPlayerTrack *pTrack = g_value_get_pointer (pValue);
            gchar *sArtist = NULL;
            gchar *sTitle = NULL;
            gchar *sAlbum = NULL;
            gchar *sArtUrl = NULL;

            if (pTrack != NULL)
            {
                sArtist = g_strdup (pTrack->sArtist);
                sTitle = g_strdup (pTrack->sTitle);
                sAlbum = g_strdup (pTrack->sAlbum);
                sArtUrl = g_strdup (pTrack->sArtUrl);
            }

            g_clear_pointer (&self->pPrivate->cCurrentTrack.sArtist, g_free);
            g_clear_pointer (&self->pPrivate->cCurrentTrack.sTitle, g_free);
            g_clear_pointer (&self->pPrivate->cCurrentTrack.sAlbum, g_free);
            g_clear_pointer (&self->pPrivate->cCurrentTrack.sArtUrl, g_free);
            self->pPrivate->cCurrentTrack.sArtist = sArtist;
            self->pPrivate->cCurrentTrack.sTitle = sTitle;
            self->pPrivate->cCurrentTrack.sAlbum = sAlbum;
            self->pPrivate->cCurrentTrack.sArtUrl = sArtUrl;
            self->pPrivate->bHasCurrentTrack = pTrack != NULL;

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (pObject, nProperty, pSpec);

            break;
        }
    }
}

static void finalize (GObject *pObject)
{
    MediaPlayer *self = MEDIA_PLAYER (pObject);

    g_clear_pointer (&self->pPrivate->sId, g_free);
    g_clear_pointer (&self->pPrivate->sName, g_free);
    g_clear_pointer (&self->pPrivate->sState, g_free);
    g_clear_pointer (&self->pPrivate->sDBusName, g_free);
    g_clear_object (&self->pPrivate->pIcon);
    g_clear_pointer (&self->pPrivate->cCurrentTrack.sArtist, g_free);
    g_clear_pointer (&self->pPrivate->cCurrentTrack.sTitle, g_free);
    g_clear_pointer (&self->pPrivate->cCurrentTrack.sAlbum, g_free);
    g_clear_pointer (&self->pPrivate->cCurrentTrack.sArtUrl, g_free);

    G_OBJECT_CLASS (mediaPlayer_parent_class)->finalize (pObject);
}

static void mediaPlayer_class_init (MediaPlayerClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->get_property = getProperty;
    pObjectClass->set_property = setProperty;
    pObjectClass->finalize = finalize;
    m_lProperties[PLAYER_PROP_ID] = g_param_spec_string ("id", "ID", "Desktop application ID", "", G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_NAME] = g_param_spec_string ("name", "Name", "Player name", "", G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_STATE] = g_param_spec_string ("state", "State", "Playback state", "Paused", G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_ICON] = g_param_spec_object ("icon", "Icon", "Player icon", G_TYPE_ICON, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_DBUS_NAME] = g_param_spec_string ("dbus-name", "D-Bus name", "MPRIS bus name", NULL, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_IS_RUNNING] = g_param_spec_boolean ("is-running", "Running", "Whether a player instance is attached", FALSE, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_CAN_RAISE] = g_param_spec_boolean ("can-raise", "Can raise", "Whether the player can be raised", TRUE, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_CAN_DO_NEXT] = g_param_spec_boolean ("can-do-next", "Can go next", "Whether next is supported", FALSE, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_CAN_DO_PREV] = g_param_spec_boolean ("can-do-prev", "Can go previous", "Whether previous is supported", FALSE, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_CAN_DO_PLAY] = g_param_spec_boolean ("can-do-play", "Can play", "Whether play is supported", FALSE, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    m_lProperties[PLAYER_PROP_CURRENT_TRACK] = g_param_spec_pointer ("current-track", "Current track", "Current media track", G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties (pObjectClass, PLAYER_PROP_LAST, m_lProperties);
    m_lSignals[PLAYER_SIGNAL_PLAYLISTS_CHANGED] = g_signal_new ("playlists-changed", MEDIA_PLAYER_TYPE, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void mediaPlayer_init (MediaPlayer *self)
{
    self->pPrivate = mediaPlayer_get_instance_private (self);
    self->pPrivate->sState = g_strdup ("Paused");
}

const gchar* mediaPlayerGetId (MediaPlayer *self)
{
    return self->pPrivate->sId;
}

const gchar* mediaPlayerGetName (MediaPlayer *self)
{
    return self->pPrivate->sName;
}

const gchar* mediaPlayerGetState (MediaPlayer *self)
{
    return self->pPrivate->sState;
}

void mediaPlayerSetState (MediaPlayer *self, const gchar *sState)
{
    g_object_set (self, "state", sState, NULL);
}

GIcon* mediaPlayerGetIcon (MediaPlayer *self)
{
    return self->pPrivate->pIcon;
}

const gchar* mediaPlayerGetDbusName (MediaPlayer *self)
{
    return self->pPrivate->sDBusName;
}

gboolean mediaPlayerGetIsRunning (MediaPlayer *self)
{
    return self->pPrivate->bIsRunning;
}

gboolean mediaPlayerGetCanRaise (MediaPlayer *self)
{
    return self->pPrivate->bCanRaise;
}

gboolean mediaPlayerGetCanDoNext (MediaPlayer *self)
{
    return self->pPrivate->bCanDoNext;
}

gboolean mediaPlayerGetCanDoPrev (MediaPlayer *self)
{
    return self->pPrivate->bCanDoPrev;
}

gboolean mediaPlayerGetCanDoPlay (MediaPlayer *self)
{
    return self->pPrivate->bCanDoPlay;
}

MediaPlayerTrack* mediaPlayerGetCurrentTrack (MediaPlayer *self)
{
    return self->pPrivate->bHasCurrentTrack ? &self->pPrivate->cCurrentTrack : NULL;
}

void mediaPlayerSetCurrentTrack (MediaPlayer *self, const MediaPlayerTrack *pTrack)
{
    g_object_set (self, "current-track", pTrack, NULL);
}

void mediaPlayerActivate (MediaPlayer *self)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);

    if (pClass->activate != NULL)
    {
        pClass->activate (self);
    }
}

void mediaPlayerPlayPause (MediaPlayer *self)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);

    if (pClass->playPause != NULL)
    {
        pClass->playPause (self);
    }
}

void mediaPlayerNext (MediaPlayer *self)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);

    if (pClass->next != NULL)
    {
        pClass->next (self);
    }
}

void mediaPlayerPrevious (MediaPlayer *self)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);

    if (pClass->previous != NULL)
    {
        pClass->previous (self);
    }
}

guint mediaPlayerGetNumPlaylists (MediaPlayer *self)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);
    guint nCount = 0;

    if (pClass->getNumPlaylists != NULL)
    {
        nCount = pClass->getNumPlaylists (self);
    }

    return nCount;
}

const gchar* mediaPlayerGetPlaylistId (MediaPlayer *self, gint nIndex)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);
    const gchar *sResult = "";

    if (pClass->getPlaylistId != NULL)
    {
        sResult = pClass->getPlaylistId (self, nIndex);
    }

    return sResult;
}

const gchar* mediaPlayerGetPlaylistName (MediaPlayer *self, gint nIndex)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);
    const gchar *sResult = "";

    if (pClass->getPlaylistName != NULL)
    {
        sResult = pClass->getPlaylistName (self, nIndex);
    }

    return sResult;
}

void mediaPlayerActivatePlaylistByName (MediaPlayer *self, const gchar *sPlaylist)
{
    MediaPlayerClass *pClass = MEDIA_PLAYER_GET_CLASS (self);

    if (pClass->activatePlaylistByName != NULL)
    {
        pClass->activatePlaylistByName (self, sPlaylist);
    }
}

void mediaPlayerSetIdentity (MediaPlayer *self, const gchar *sId, const gchar *sName, GIcon *pIcon)
{
    g_free (self->pPrivate->sId);
    self->pPrivate->sId = g_strdup (sId);
    g_free (self->pPrivate->sName);
    self->pPrivate->sName = g_strdup (sName);
    g_set_object (&self->pPrivate->pIcon, pIcon);
    g_object_notify (G_OBJECT (self), "id");
    g_object_notify (G_OBJECT (self), "name");
    g_object_notify (G_OBJECT (self), "icon");
}

void mediaPlayerSetRunning (MediaPlayer *self, gboolean bRunning, const gchar *sBusName)
{
    gboolean bRunningChanged = (self->pPrivate->bIsRunning != bRunning);
    gint nNameComp = g_strcmp0 (self->pPrivate->sDBusName, sBusName);
    gboolean bNameChanged = nNameComp != 0;
    self->pPrivate->bIsRunning = bRunning;
    g_free (self->pPrivate->sDBusName);
    self->pPrivate->sDBusName = g_strdup (sBusName);

    if (bRunningChanged)
    {
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_IS_RUNNING]);
    }

    if (bNameChanged)
    {
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_DBUS_NAME]);
    }
}

void mediaPlayerSetCanRaise (MediaPlayer *self, gboolean bCanRaise)
{
    if (self->pPrivate->bCanRaise != bCanRaise)
    {
        self->pPrivate->bCanRaise = bCanRaise;
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_CAN_RAISE]);
    }
}

void mediaPlayerSetCapabilities (MediaPlayer *self, gboolean bCanPlay, gboolean bCanNext, gboolean bCanPrevious)
{
    gboolean bPlayChanged = (self->pPrivate->bCanDoPlay != bCanPlay);
    gboolean bNextChanged = (self->pPrivate->bCanDoNext != bCanNext);
    gboolean bPreviousChanged = (self->pPrivate->bCanDoPrev != bCanPrevious);
    self->pPrivate->bCanDoPlay = bCanPlay;
    self->pPrivate->bCanDoNext = bCanNext;
    self->pPrivate->bCanDoPrev = bCanPrevious;

    if (bPlayChanged)
    {
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_CAN_DO_PLAY]);
    }

    if (bNextChanged)
    {
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_CAN_DO_NEXT]);
    }

    if (bPreviousChanged)
    {
        g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[PLAYER_PROP_CAN_DO_PREV]);
    }
}

void mediaPlayerEmitPlaylistsChanged (MediaPlayer *self)
{
    g_signal_emit (self, m_lSignals[PLAYER_SIGNAL_PLAYLISTS_CHANGED], 0);
}

enum
{
    PLAYER_LIST_SIGNAL_ADDED,
    PLAYER_LIST_SIGNAL_REMOVED,
    PLAYER_LIST_SIGNAL_LAST
};
