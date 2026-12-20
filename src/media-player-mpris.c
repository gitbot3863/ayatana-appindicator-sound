#include "media-player-mpris.h"

G_DEFINE_TYPE_WITH_PRIVATE (MediaPlayerMpris, mediaPlayerMpris, MEDIA_PLAYER_TYPE)

typedef struct
{
    gchar *sPath;
    gchar *sName;
    gchar *sIconPath;
} Playlist;

typedef struct
{
    MediaPlayer *pPlayer;
    guint64 nGeneration;
} AsyncRequest;

static MediaPlayerMprisPrivate* getPrivate (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = MEDIA_PLAYER_MPRIS (self)->pPrivate;

    return pPrivate;
}

static AsyncRequest* asyncRequestNew (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    AsyncRequest *pRequest = g_new0 (AsyncRequest, 1);
    pRequest->pPlayer = g_object_ref (self);
    pRequest->nGeneration = pPrivate->nGeneration;

    return pRequest;
}

static gboolean asyncRequestIsCurrent (AsyncRequest *pRequest)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (pRequest->pPlayer);

    return pPrivate->nGeneration == pRequest->nGeneration && pPrivate->sBusName != NULL;
}

static void asyncRequestFree (AsyncRequest *pRequest)
{
    g_object_unref (pRequest->pPlayer);
    g_free (pRequest);
}

static void onRootPropertiesChanged (GDBusProxy *pProxy G_GNUC_UNUSED, GVariant *pChanged, const gchar *const *pInvalidated G_GNUC_UNUSED, gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);
    GVariant *pValue = g_variant_lookup_value (pChanged, "CanRaise", G_VARIANT_TYPE_BOOLEAN);

    if (pValue != NULL)
    {
        gboolean bCanRaise = g_variant_get_boolean (pValue);
        mediaPlayerSetCanRaise (self, bCanRaise);
        g_variant_unref (pValue);
    }
}

static void playlistFree (gpointer pData)
{
    Playlist *pPlaylist = pData;
    g_free (pPlaylist->sPath);
    g_free (pPlaylist->sName);
    g_free (pPlaylist->sIconPath);
    g_free (pPlaylist);
}

static gchar* sanitizeMetadata (GVariant *pValue)
{
    gchar *sValue = NULL;

    if (pValue == NULL)
    {
        sValue = g_strdup ("");

        return sValue;
    }

    gboolean bIsString = g_variant_is_of_type (pValue, G_VARIANT_TYPE_STRING);
    gboolean bIsStringArray = g_variant_is_of_type (pValue, G_VARIANT_TYPE_STRING_ARRAY);

    if (bIsString)
    {
        sValue = g_variant_dup_string (pValue, NULL);
    }
    else if (bIsStringArray)
    {
        gchar **lValues = g_variant_dup_strv (pValue, NULL);
        sValue = g_strjoinv (",", lValues);
        g_strfreev (lValues);
    }
    else
    {
        sValue = g_strdup ("");
    }

    return sValue;
}

static void updateMetadata (MediaPlayer *self, GVariant *pMetadata)
{
    gboolean bHasMetadata = FALSE;

    if (pMetadata != NULL)
    {
        bHasMetadata = g_variant_is_of_type (pMetadata, G_VARIANT_TYPE_VARDICT);
    }

    gchar *sArtist = NULL;
    gchar *sTitle = NULL;
    gchar *sAlbum = NULL;
    gchar *sArtUrl = NULL;
    MediaPlayerTrack cTrack = {0};
    gboolean bHasTrack = FALSE;

    if (bHasMetadata)
    {
        GVariant *pValue = g_variant_lookup_value (pMetadata, "xesam:artist", NULL);
        sArtist = sanitizeMetadata (pValue);
        g_clear_pointer (&pValue, g_variant_unref);

        pValue = g_variant_lookup_value (pMetadata, "xesam:title", NULL);
        sTitle = sanitizeMetadata (pValue);
        g_clear_pointer (&pValue, g_variant_unref);

        pValue = g_variant_lookup_value (pMetadata, "xesam:album", NULL);
        sAlbum = sanitizeMetadata (pValue);
        g_clear_pointer (&pValue, g_variant_unref);

        pValue = g_variant_lookup_value (pMetadata, "mpris:artUrl", NULL);
        sArtUrl = sanitizeMetadata (pValue);
        g_clear_pointer (&pValue, g_variant_unref);

        cTrack.sArtist = sArtist;
        cTrack.sTitle = sTitle;
        cTrack.sAlbum = sAlbum;
        cTrack.sArtUrl = sArtUrl;
        bHasTrack = TRUE;
    }

    mediaPlayerSetCurrentTrack (self, bHasTrack ? &cTrack : NULL);

    g_free (sArtist);
    g_free (sTitle);
    g_free (sAlbum);
    g_free (sArtUrl);
}

static void updateCapabilities (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    gboolean bCanPlay = FALSE;
    gboolean bCanPause = FALSE;
    gboolean bCanNext = FALSE;
    gboolean bCanPrevious = FALSE;

    if (pPrivate->pPlayerProxy != NULL)
    {
        GVariant *pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "CanPlay");

        if (pValue != NULL)
        {
            bCanPlay = g_variant_get_boolean (pValue);
            g_variant_unref (pValue);
        }

        pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "CanPause");

        if (pValue != NULL)
        {
            bCanPause = g_variant_get_boolean (pValue);
            g_variant_unref (pValue);
        }

        pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "CanGoNext");

        if (pValue != NULL)
        {
            bCanNext = g_variant_get_boolean (pValue);
            g_variant_unref (pValue);
        }

        pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "CanGoPrevious");

        if (pValue != NULL)
        {
            bCanPrevious = g_variant_get_boolean (pValue);
            g_variant_unref (pValue);
        }
    }

    mediaPlayerSetCapabilities (self, bCanPlay || bCanPause, bCanNext, bCanPrevious);
}

static void onRefreshPlaylistsReady (GObject *pSource, GAsyncResult *pResult, gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    GError *pError = NULL;
    GVariant *pReply = g_dbus_proxy_call_finish (G_DBUS_PROXY (pSource), pResult, &pError);
    GPtrArray *pPlaylists = g_ptr_array_new_with_free_func (playlistFree);

    if (pPrivate->pPlaylistsProxy != G_DBUS_PROXY (pSource))
    {
        g_clear_pointer (&pReply, g_variant_unref);
        g_clear_error (&pError);
        g_ptr_array_unref (pPlaylists);
        g_object_unref (self);

        return;
    }

    if (pReply == NULL)
    {
        g_warning ("Could not fetch MPRIS playlists: %s", pError != NULL ? pError->message : "unknown error");
        g_clear_error (&pError);
    }
    else
    {
        GVariantIter cIter = {0};
        GVariant *pArray = g_variant_get_child_value (pReply, 0);
        g_variant_iter_init (&cIter, pArray);
        const gchar *sPath = NULL;
        const gchar *sName = NULL;
        const gchar *sIcon = NULL;
        gboolean bHasNext = g_variant_iter_next (&cIter, "(&o&s&s)", &sPath, &sName, &sIcon);

        while (bHasNext)
        {
            Playlist *pPlaylist = g_new0 (Playlist, 1);
            pPlaylist->sPath = g_strdup (sPath);
            pPlaylist->sName = g_strdup (sName);
            pPlaylist->sIconPath = g_strdup (sIcon);
            g_ptr_array_add (pPlaylists, pPlaylist);
            bHasNext = g_variant_iter_next (&cIter, "(&o&s&s)", &sPath, &sName, &sIcon);
        }

        g_variant_unref (pArray);
        g_variant_unref (pReply);
    }

    g_ptr_array_unref (pPrivate->lPlaylists);
    pPrivate->lPlaylists = pPlaylists;
    mediaPlayerEmitPlaylistsChanged (self);
    g_object_unref (self);
}

static void refreshPlaylists (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->pPlaylistsProxy == NULL)
    {
        return;
    }

    GVariant *pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlaylistsProxy, "PlaylistCount");
    guint nCount = 0;

    if (pValue != NULL)
    {
        nCount = g_variant_get_uint32 (pValue);
        g_variant_unref (pValue);
    }

    if (nCount == 0)
    {
        g_ptr_array_set_size (pPrivate->lPlaylists, 0);
        mediaPlayerEmitPlaylistsChanged (self);

        return;
    }

    GVariant *pArguments = g_variant_new ("(uusb)", 0u, 100u, "Alphabetical", FALSE);
    MediaPlayer *pPlayerRef = g_object_ref (self);
    g_dbus_proxy_call (pPrivate->pPlaylistsProxy, "GetPlaylists", pArguments, G_DBUS_CALL_FLAGS_NONE, -1, NULL, onRefreshPlaylistsReady, pPlayerRef);
}

static gboolean onPlayTimeout (gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    pPrivate->nPlayTimeoutId = 0;

    if (pPrivate->pPlayerProxy != NULL)
    {
        g_dbus_proxy_call (pPrivate->pPlayerProxy, "PlayPause", NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    }

    return G_SOURCE_REMOVE;
}

static gboolean onPlaylistTimeout (gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    pPrivate->nPlaylistTimeoutId = 0;
    refreshPlaylists (self);

    return G_SOURCE_REMOVE;
}

static void onPropertiesChanged (GDBusProxy *pProxy G_GNUC_UNUSED, GVariant *pChanged, const gchar *const *pInvalidated G_GNUC_UNUSED, gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);

    const gchar *sPlaybackStatus = NULL;
    gboolean bPlaybackStatusChanged = g_variant_lookup (pChanged, "PlaybackStatus", "&s", &sPlaybackStatus);

    if (bPlaybackStatusChanged)
    {
        mediaPlayerSetState (self, sPlaybackStatus);
    }

    gboolean bCapabilityChanged = FALSE;
    const gchar *lCapabilityNames[] = { "CanGoNext", "CanGoPrevious", "CanPlay", "CanPause", NULL };
    GVariant *pValue = NULL;

    for (guint nIndex = 0; lCapabilityNames[nIndex] != NULL; nIndex++)
    {
        pValue = g_variant_lookup_value (pChanged, lCapabilityNames[nIndex], G_VARIANT_TYPE_BOOLEAN);

        if (pValue != NULL)
        {
            bCapabilityChanged = TRUE;
            g_variant_unref (pValue);
        }
    }

    if (bCapabilityChanged)
    {
        updateCapabilities (self);
    }

    pValue = g_variant_lookup_value (pChanged, "Metadata", G_VARIANT_TYPE_VARDICT);

    if (pValue != NULL)
    {
        updateMetadata (self, pValue);
        g_variant_unref (pValue);
    }
}

static void onPlaylistsPropertiesChanged (GDBusProxy *pProxy G_GNUC_UNUSED, GVariant *pChanged, const gchar *const *pInvalidated G_GNUC_UNUSED, gpointer pUserData)
{
    MediaPlayer *self = MEDIA_PLAYER (pUserData);
    GVariant *pValue = g_variant_lookup_value (pChanged, "PlaylistCount", G_VARIANT_TYPE_UINT32);

    if (pValue != NULL)
    {
        g_variant_unref (pValue);
        refreshPlaylists (self);
    }
}

static void onProxyReady (GObject *pSource G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    AsyncRequest *pRequest = pUserData;
    MediaPlayer *self = pRequest->pPlayer;
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    GError *pError = NULL;
    GDBusProxy *pProxy = g_dbus_proxy_new_for_bus_finish (pResult, &pError);

    gboolean bIsCurrent = asyncRequestIsCurrent (pRequest);

    if (!bIsCurrent)
    {
        g_clear_object (&pProxy);
        g_clear_error (&pError);
        asyncRequestFree (pRequest);

        return;
    }

    if (pProxy == NULL)
    {
        g_warning ("Unable to attach to media player: %s", pError != NULL ? pError->message : "unknown error");
        g_clear_error (&pError);
        mediaPlayerSetRunning (self, FALSE, NULL);
        g_clear_object (&pPrivate->pRootProxy);
        g_clear_pointer (&pPrivate->sBusName, g_free);
        asyncRequestFree (pRequest);

        return;
    }

    g_set_object (&pPrivate->pPlayerProxy, pProxy);
    g_signal_connect (pPrivate->pPlayerProxy, "g-properties-changed", G_CALLBACK (onPropertiesChanged), self);
    mediaPlayerSetRunning (self, TRUE, pPrivate->sBusName);

    GVariant *pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "PlaybackStatus");

    if (pValue != NULL)
    {
        const gchar *sState = g_variant_get_string (pValue, NULL);
        mediaPlayerSetState (self, sState);
        g_variant_unref (pValue);
    }
    else
    {
        mediaPlayerSetState (self, "Unknown");
    }

    pValue = g_dbus_proxy_get_cached_property (pPrivate->pPlayerProxy, "Metadata");
    updateMetadata (self, pValue);
    g_clear_pointer (&pValue, g_variant_unref);
    updateCapabilities (self);

    if (pPrivate->bPlayWhenAttached)
    {
        MediaPlayer *pPlayerRef = g_object_ref (self);
        pPrivate->nPlayTimeoutId = g_timeout_add_full (G_PRIORITY_DEFAULT, 1000, onPlayTimeout, pPlayerRef, g_object_unref);
        pPrivate->bPlayWhenAttached = FALSE;
    }

    g_object_unref (pProxy);
    asyncRequestFree (pRequest);
}

static void onPlaylistsProxyReady (GObject *pSource G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    AsyncRequest *pRequest = pUserData;
    MediaPlayer *self = pRequest->pPlayer;
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    GError *pError = NULL;
    GDBusProxy *pProxy = g_dbus_proxy_new_for_bus_finish (pResult, &pError);
    gboolean bIsCurrent = asyncRequestIsCurrent (pRequest);

    if (!bIsCurrent)
    {
        g_clear_object (&pProxy);
        g_clear_error (&pError);
        asyncRequestFree (pRequest);

        return;
    }

    if (pProxy == NULL)
    {
        g_debug ("MPRIS playlists interface is unavailable: %s", pError != NULL ? pError->message : "unknown error");
        g_clear_error (&pError);
        asyncRequestFree (pRequest);

        return;
    }

    g_set_object (&pPrivate->pPlaylistsProxy, pProxy);
    g_signal_connect (pPrivate->pPlaylistsProxy, "g-properties-changed", G_CALLBACK (onPlaylistsPropertiesChanged), self);

    if (pPrivate->nPlaylistTimeoutId != 0)
    {
        g_source_remove (pPrivate->nPlaylistTimeoutId);
    }

    MediaPlayer *pPlayerRef = g_object_ref (self);
    pPrivate->nPlaylistTimeoutId = g_timeout_add_full (G_PRIORITY_DEFAULT, 500, onPlaylistTimeout, pPlayerRef, g_object_unref);

    g_object_unref (pProxy);
    asyncRequestFree (pRequest);
}

static void mprisCall (MediaPlayer *self, const gchar *sMethod)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->pPlayerProxy != NULL)
    {
        g_dbus_proxy_call (pPrivate->pPlayerProxy, sMethod, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    }
}

static void activate (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->pPlayerProxy == NULL)
    {
        GError *pError = NULL;
        gboolean bLaunched = g_app_info_launch (G_APP_INFO (pPrivate->pAppInfo), NULL, NULL, &pError);

        if (!bLaunched)
        {
            const gchar *sAppName = g_app_info_get_name (G_APP_INFO (pPrivate->pAppInfo));
            g_warning ("Unable to activate %s: %s", sAppName, pError != NULL ? pError->message : "unknown error");
            g_clear_error (&pError);

            return;
        }

        mediaPlayerSetState (self, "Launching");
    }
    else if (pPrivate->pRootProxy != NULL)
    {
        GVariant *pValue = g_dbus_proxy_get_cached_property (pPrivate->pRootProxy, "CanRaise");
        gboolean bCanRaise = TRUE;

        if (pValue != NULL)
        {
            bCanRaise = g_variant_get_boolean (pValue);
        }

        g_clear_pointer (&pValue, g_variant_unref);

        if (bCanRaise)
        {
            g_dbus_proxy_call (pPrivate->pRootProxy, "Raise", NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
        }
    }
}

static void playPause (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->pPlayerProxy != NULL)
    {
        mprisCall (self, "PlayPause");
    }
    else
    {
        const gchar *sState = mediaPlayerGetState (self);
        gint nStateComp = g_strcmp0 (sState, "Launching");
        gboolean bIsLaunching = nStateComp == 0;

        if (!bIsLaunching)
        {
            pPrivate->bPlayWhenAttached = TRUE;
            activate (self);
        }
    }
}

static void mediaPlayerMprisNext (MediaPlayer *self)
{
    mprisCall (self, "Next");
}

static void mediaPlayerMprisPrevious (MediaPlayer *self)
{
    mprisCall (self, "Previous");
}

static guint getNumPlaylists (MediaPlayer *self)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->lPlaylists == NULL)
    {
        return 0;
    }

    return pPrivate->lPlaylists->len;
}

static const gchar* getPlaylistId (MediaPlayer *self, gint nIndex)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->lPlaylists == NULL || nIndex < 0 || (guint) nIndex >= pPrivate->lPlaylists->len)
    {
        return "";
    }

    Playlist *pPlaylist = g_ptr_array_index (pPrivate->lPlaylists, nIndex);

    return pPlaylist->sPath;
}

static const gchar* getPlaylistName (MediaPlayer *self, gint nIndex)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->lPlaylists == NULL || nIndex < 0 || (guint) nIndex >= pPrivate->lPlaylists->len)
    {
        return "";
    }

    Playlist *pPlaylist = g_ptr_array_index (pPrivate->lPlaylists, nIndex);

    return pPlaylist->sName;
}

static void activatePlaylistByName (MediaPlayer *self, const gchar *sPlaylist)
{
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);

    if (pPrivate->pPlaylistsProxy != NULL)
    {
        GVariant *pArguments = g_variant_new ("(o)", sPlaylist);
        g_dbus_proxy_call (pPrivate->pPlaylistsProxy, "ActivatePlaylist", pArguments, G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    }
}

static void finalize (GObject *pObject)
{
    MediaPlayerMpris *self = MEDIA_PLAYER_MPRIS (pObject);
    MediaPlayerMprisPrivate *pPrivate = self->pPrivate;

    if (pPrivate->nPlaylistTimeoutId != 0)
    {
        g_source_remove (pPrivate->nPlaylistTimeoutId);
    }

    if (pPrivate->nPlayTimeoutId != 0)
    {
        g_source_remove (pPrivate->nPlayTimeoutId);
    }

    g_clear_object (&pPrivate->pAppInfo);
    g_clear_object (&pPrivate->pRootProxy);
    g_clear_object (&pPrivate->pPlayerProxy);
    g_clear_object (&pPrivate->pPlaylistsProxy);
    g_clear_pointer (&pPrivate->sBusName, g_free);
    g_clear_pointer (&pPrivate->lPlaylists, g_ptr_array_unref);

    G_OBJECT_CLASS (mediaPlayerMpris_parent_class)->finalize (pObject);
}

gboolean mediaPlayerMprisIsAttached (MediaPlayer *self)
{
    g_return_val_if_fail (IS_MEDIA_PLAYER_MPRIS (self), FALSE);

    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    gboolean bAttached = pPrivate->sBusName != NULL;

    return bAttached;
}

void mediaPlayerMprisAttach (MediaPlayer *self, GDBusProxy *pRootProxy, const gchar *sBusName)
{
    g_return_if_fail (IS_MEDIA_PLAYER_MPRIS (self));
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    g_return_if_fail (pPrivate->sBusName == NULL && pPrivate->pPlayerProxy == NULL);

    pPrivate->nGeneration++;
    g_set_object (&pPrivate->pRootProxy, pRootProxy);
    g_signal_connect (pPrivate->pRootProxy, "g-properties-changed", G_CALLBACK (onRootPropertiesChanged), self);
    g_free (pPrivate->sBusName);
    pPrivate->sBusName = g_strdup (sBusName);

    GVariant *pValue = g_dbus_proxy_get_cached_property (pRootProxy, "CanRaise");
    gboolean bCanRaise = pValue == NULL;

    if (pValue != NULL)
    {
        bCanRaise = g_variant_get_boolean (pValue);
    }

    mediaPlayerSetCanRaise (self, bCanRaise);
    g_clear_pointer (&pValue, g_variant_unref);

    AsyncRequest *pPlayerRequest = asyncRequestNew (self);
    AsyncRequest *pPlaylistsRequest = asyncRequestNew (self);
    g_dbus_proxy_new_for_bus (G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES, NULL, sBusName, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", NULL, onProxyReady, pPlayerRequest);
    g_dbus_proxy_new_for_bus (G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES, NULL, sBusName, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Playlists", NULL, onPlaylistsProxyReady, pPlaylistsRequest);
}

void mediaPlayerMprisDetach (MediaPlayer *self)
{
    g_return_if_fail (IS_MEDIA_PLAYER_MPRIS (self));
    MediaPlayerMprisPrivate *pPrivate = getPrivate (self);
    pPrivate->nGeneration++;
    g_clear_object (&pPrivate->pRootProxy);
    g_clear_object (&pPrivate->pPlayerProxy);
    g_clear_object (&pPrivate->pPlaylistsProxy);
    g_clear_pointer (&pPrivate->sBusName, g_free);
    pPrivate->bPlayWhenAttached = FALSE;

    if (pPrivate->nPlaylistTimeoutId != 0)
    {
        g_source_remove (pPrivate->nPlaylistTimeoutId);
        pPrivate->nPlaylistTimeoutId = 0;
    }

    if (pPrivate->nPlayTimeoutId != 0)
    {
        g_source_remove (pPrivate->nPlayTimeoutId);
        pPrivate->nPlayTimeoutId = 0;
    }

    g_ptr_array_set_size (pPrivate->lPlaylists, 0);
    mediaPlayerSetRunning (self, FALSE, NULL);
    mediaPlayerSetCanRaise (self, TRUE);
    mediaPlayerSetCapabilities (self, FALSE, FALSE, FALSE);
    mediaPlayerSetState (self, "Paused");
    mediaPlayerSetCurrentTrack (self, NULL);
    mediaPlayerEmitPlaylistsChanged (self);
}

static void mediaPlayerMpris_class_init (MediaPlayerMprisClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    MediaPlayerClass *pPlayerClass = MEDIA_PLAYER_CLASS (pClass);

    pObjectClass->finalize = finalize;
    pPlayerClass->activate = activate;
    pPlayerClass->playPause = playPause;
    pPlayerClass->next = mediaPlayerMprisNext;
    pPlayerClass->previous = mediaPlayerMprisPrevious;
    pPlayerClass->getNumPlaylists = getNumPlaylists;
    pPlayerClass->getPlaylistId = getPlaylistId;
    pPlayerClass->getPlaylistName = getPlaylistName;
    pPlayerClass->activatePlaylistByName = activatePlaylistByName;
}

static void mediaPlayerMpris_init (MediaPlayerMpris *self)
{
    self->pPrivate = mediaPlayerMpris_get_instance_private (self);
    MediaPlayerMprisPrivate *pPrivate = self->pPrivate;

    pPrivate->lPlaylists = g_ptr_array_new_with_free_func (playlistFree);
}

MediaPlayer* mediaPlayerMpris_new (GDesktopAppInfo *pAppInfo)
{
    MediaPlayer *pPlayer = g_object_new (MEDIA_PLAYER_MPRIS_TYPE, NULL);
    MediaPlayerMprisPrivate *pPrivate = getPrivate (pPlayer);
    GIcon *pIcon = g_app_info_get_icon (G_APP_INFO (pAppInfo));

    pPrivate->pAppInfo = g_object_ref (pAppInfo);
    const gchar *sAppId = g_app_info_get_id (G_APP_INFO (pAppInfo));
    const gchar *sAppName = g_app_info_get_name (G_APP_INFO (pAppInfo));
    mediaPlayerSetIdentity (pPlayer, sAppId, sAppName, pIcon);

    return pPlayer;
}
