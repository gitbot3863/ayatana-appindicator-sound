#include "media-player-list.h"
#include "media-player-mpris.h"
#include "bus-watch-namespace.h"

G_DEFINE_TYPE_WITH_PRIVATE (MediaPlayerList, mediaPlayerList, G_TYPE_OBJECT)

enum
{
    PLAYER_LIST_SIGNAL_ADDED,
    PLAYER_LIST_SIGNAL_REMOVED,
    PLAYER_LIST_SIGNAL_LAST
};

static guint m_lSignals[PLAYER_LIST_SIGNAL_LAST];

static gchar* getAppId (const gchar *sDesktopId)
{
    gchar *sAppId = NULL;
    gboolean bHasDesktopSuffix = g_str_has_suffix (sDesktopId, ".desktop");

    if (bHasDesktopSuffix)
    {
        sAppId = g_strdup (sDesktopId);
    }
    else
    {
        sAppId = g_strconcat (sDesktopId, ".desktop", NULL);
    }

    return sAppId;
}

static gboolean isBlacklisted (MediaPlayerList *self, const gchar *sDesktopId)
{
    gchar **lBlacklisted = g_settings_get_strv (self->pPrivate->pSettings, "blacklisted-media-players");
    gchar *sId = g_strdup (sDesktopId != NULL ? sDesktopId : "");
    gboolean bHasDesktopSuffix = g_str_has_suffix (sId, ".desktop");

    if (bHasDesktopSuffix)
    {
        gsize nIdLength = strlen (sId);
        gsize nDesktopExtensionLength = strlen (".desktop");
        sId[nIdLength - nDesktopExtensionLength] = '\0';
    }

    gboolean bBlacklisted = FALSE;

    for (guint nIndex = 0; lBlacklisted[nIndex] != NULL; nIndex++)
    {
        gint nIdComp = g_strcmp0 (sId, lBlacklisted[nIndex]);

        if (nIdComp == 0)
        {
            bBlacklisted = TRUE;

            break;
        }
    }

    g_free (sId);
    g_strfreev (lBlacklisted);

    return bBlacklisted;
}

static void remove (MediaPlayerList *self, const gchar *sAppId)
{
    MediaPlayer *pPlayer = g_hash_table_lookup (self->pPrivate->dPlayers, sAppId);

    if (pPlayer != NULL)
    {
        mediaPlayerMprisDetach (pPlayer);
        mediaPlayerListRemove (MEDIA_PLAYER_LIST (self), pPlayer);
        g_hash_table_remove (self->pPrivate->dPlayers, sAppId);
    }
}

static GDBusProxy* getRootProxy (GDBusConnection *pConnection, const gchar *sBusName, GError **pError)
{
    GDBusProxy *pProxy = g_dbus_proxy_new_sync (pConnection, G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES, NULL, sBusName, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2", NULL, pError);

    return pProxy;
}

static void attach (MediaPlayerList *self, const gchar *sBusName, const gchar *sDesktopId, GDBusProxy *pRootProxy)
{
    gboolean bBlacklisted = isBlacklisted (self, sDesktopId);

    if (bBlacklisted)
    {
        g_debug ("Ignoring blacklisted media player: %s", sDesktopId);

        return;
    }

    gchar *sAppId = getAppId (sDesktopId);
    MediaPlayer *pPlayer = g_hash_table_lookup (self->pPrivate->dPlayers, sAppId);
    gboolean bWebBrowser = FALSE;
    GDesktopAppInfo *pAppInfo = NULL;

    if (pPlayer == NULL)
    {
        pAppInfo = g_desktop_app_info_new (sAppId);

        if (pAppInfo == NULL)
        {
            g_debug ("Unable to find application '%s'", sAppId);
            g_free (sAppId);

            return;
        }

        const gchar *sCategories = g_desktop_app_info_get_categories (pAppInfo);

        if (sCategories != NULL)
        {
            gchar **lCategories = g_strsplit (sCategories, ";", -1);

            for (guint nIndex = 0; lCategories[nIndex] != NULL; nIndex++)
            {
                gint nCategoryComp = g_strcmp0 (lCategories[nIndex], "WebBrowser");

                if (nCategoryComp == 0)
                {
                    bWebBrowser = TRUE;

                    break;
                }
            }

            g_strfreev (lCategories);
        }

        if (bWebBrowser)
        {
            g_debug ("Ignoring web browser media player: %s", sAppId);
            g_object_unref (pAppInfo);
            g_free (sAppId);

            return;
        }

        pPlayer = mediaPlayerMpris_new (pAppInfo);
        gchar *sPlayerId = g_strdup (sAppId);
        MediaPlayer *pPlayerRef = g_object_ref (pPlayer);
        g_hash_table_insert (self->pPrivate->dPlayers, sPlayerId, pPlayerRef);
        mediaPlayerListAdd (MEDIA_PLAYER_LIST (self), pPlayer);
        g_object_unref (pAppInfo);
        g_object_unref (pPlayer);
        pPlayer = g_hash_table_lookup (self->pPrivate->dPlayers, sAppId);
    }

    g_free (sAppId);

    gboolean bIsAttached = mediaPlayerMprisIsAttached (pPlayer);

    if (bIsAttached)
    {
        return;
    }

    mediaPlayerMprisAttach (pPlayer, pRootProxy, sBusName);
}

static void onNameAppeared (GDBusConnection *pConnection, const gchar *sName, const gchar *sOwner G_GNUC_UNUSED, gpointer pUserData)
{
    MediaPlayerList *self = MEDIA_PLAYER_LIST (pUserData);

    GError *pError = NULL;
    GDBusProxy *pRootProxy = getRootProxy (pConnection, sName, &pError);

    if (pRootProxy == NULL)
    {
        g_warning ("Unable to create MPRIS proxy for '%s': %s", sName, pError != NULL ? pError->message : "unknown error");
        g_clear_error (&pError);

        return;
    }

    const gchar *sDesktopId = NULL;
    GVariant *pValue = g_dbus_proxy_get_cached_property (pRootProxy, "DesktopEntry");

    if (pValue != NULL)
    {
        sDesktopId = g_variant_get_string (pValue, NULL);
    }

    if (sDesktopId != NULL && *sDesktopId != '\0')
    {
        gchar *sBusName = g_strdup (sName);
        gchar *sPlayerId = g_strdup (sDesktopId);
        g_hash_table_replace (self->pPrivate->dBusNames, sBusName, sPlayerId);
        attach (self, sName, sDesktopId, pRootProxy);
    }
    else
    {
        g_debug ("MPRIS player '%s' does not provide a DesktopEntry", sName);
    }

    g_clear_pointer (&pValue, g_variant_unref);
    g_object_unref (pRootProxy);
}

static void onNameVanished (GDBusConnection *pConnection, const gchar *sName, gpointer pUserData)
{
    MediaPlayerList *self = MEDIA_PLAYER_LIST (pUserData);

    const gchar *sStoredDesktopId = g_hash_table_lookup (self->pPrivate->dBusNames, sName);
    gchar *sDesktopId = g_strdup (sStoredDesktopId);
    g_hash_table_remove (self->pPrivate->dBusNames, sName);

    if (sDesktopId == NULL)
    {
        return;
    }

    gchar *sAppId = getAppId (sDesktopId);
    MediaPlayer *pPlayer = g_hash_table_lookup (self->pPrivate->dPlayers, sAppId);

    const gchar *sCurrentBusName = NULL;

    if (pPlayer != NULL)
    {
        sCurrentBusName = mediaPlayerGetDbusName (pPlayer);
    }

    gint nCurrentBusNameComp = 0;

    if (sCurrentBusName != NULL)
    {
        nCurrentBusNameComp = g_strcmp0 (sCurrentBusName, sName);
    }

    gchar *sOtherBusName = NULL;

    if (pPlayer != NULL && (sCurrentBusName == NULL || nCurrentBusNameComp == 0))
    {
        GHashTableIter cIter = {0};
        g_hash_table_iter_init (&cIter, self->pPrivate->dBusNames);
        gpointer pKey = NULL;
        gpointer pValue = NULL;
        gboolean bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);

        while (bHasNext)
        {
            gint nDesktopIdComp = g_strcmp0 (pValue, sDesktopId);
            gboolean bMatches = nDesktopIdComp == 0;

            if (bMatches)
            {
                sOtherBusName = g_strdup (pKey);

                break;
            }

            bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);
        }

        if (sOtherBusName != NULL)
        {
            GError *pError = NULL;
            GDBusProxy *pRootProxy = getRootProxy (pConnection, sOtherBusName, &pError);

            if (pRootProxy != NULL)
            {
                mediaPlayerMprisDetach (pPlayer);
                mediaPlayerMprisAttach (pPlayer, pRootProxy, sOtherBusName);
                g_object_unref (pRootProxy);
            }
            else
            {
                g_warning ("Unable to reattach MPRIS player '%s': %s", sOtherBusName, pError != NULL ? pError->message : "unknown error");
                g_clear_error (&pError);
                remove (self, sAppId);
            }
        }
        else
        {
            remove (self, sAppId);
        }
    }

    g_free (sOtherBusName);
    g_free (sAppId);
    g_free (sDesktopId);
}

static void updateBlacklist (MediaPlayerList *self)
{
    GPtrArray *lRemove = g_ptr_array_new_with_free_func (g_free);
    GHashTableIter cIter = {0};
    g_hash_table_iter_init (&cIter, self->pPrivate->dPlayers);
    gpointer pKey = NULL;
    gpointer pValue = NULL;
    gboolean bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);

    while (bHasNext)
    {
        gboolean bBlacklisted = isBlacklisted (self, pKey);

        if (bBlacklisted)
        {
            gchar *sRemove = g_strdup (pKey);
            g_ptr_array_add (lRemove, sRemove);
        }

        bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);
    }

    for (guint nIndex = 0; nIndex < lRemove->len; nIndex++)
    {
        const gchar *sPlayerId = g_ptr_array_index (lRemove, nIndex);
        remove (self, sPlayerId);
    }

    g_ptr_array_unref (lRemove);

    g_hash_table_iter_init (&cIter, self->pPrivate->dBusNames);
    bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);

    while (bHasNext)
    {
        gboolean bBlacklisted = isBlacklisted (self, pValue);

        if (!bBlacklisted)
        {
            GDBusConnection *pConnection = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, NULL);

            if (pConnection != NULL)
            {
                GError *pError = NULL;
                GDBusProxy *pRootProxy = getRootProxy (pConnection, pKey, &pError);

                if (pRootProxy != NULL)
                {
                    attach (self, pKey, pValue, pRootProxy);
                    g_object_unref (pRootProxy);
                }
                else
                {
                    g_warning ("Unable to reattach MPRIS player '%s': %s", (gchar *) pKey, pError != NULL ? pError->message : "unknown error");
                    g_clear_error (&pError);
                }

                g_object_unref (pConnection);
            }
        }

        bHasNext = g_hash_table_iter_next (&cIter, &pKey, &pValue);
    }
}

static void onSettingsChanged (GSettings *pSettings G_GNUC_UNUSED, const gchar *sKey G_GNUC_UNUSED, gpointer pUserData)
{
    updateBlacklist (MEDIA_PLAYER_LIST (pUserData));
}

static void finalize (GObject *pObject)
{
    MediaPlayerList *self = MEDIA_PLAYER_LIST (pObject);

    if (self->pPrivate->nWatcherId != 0)
    {
        busUnwatchNamespace (self->pPrivate->nWatcherId);
        self->pPrivate->nWatcherId = 0;
    }

    g_clear_object (&self->pPrivate->pSettings);
    g_clear_pointer (&self->pPrivate->dPlayers, g_hash_table_unref);
    g_clear_pointer (&self->pPrivate->dBusNames, g_hash_table_unref);
    g_clear_pointer (&self->pPrivate->lPlayers, g_ptr_array_unref);

    G_OBJECT_CLASS (mediaPlayerList_parent_class)->finalize (pObject);
}

static void mediaPlayerList_class_init (MediaPlayerListClass *pClass)
{
    G_OBJECT_CLASS (pClass)->finalize = finalize;
    m_lSignals[PLAYER_LIST_SIGNAL_ADDED] = g_signal_new ("player-added", MEDIA_PLAYER_LIST_TYPE, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, MEDIA_PLAYER_TYPE);
    m_lSignals[PLAYER_LIST_SIGNAL_REMOVED] = g_signal_new ("player-removed", MEDIA_PLAYER_LIST_TYPE, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, MEDIA_PLAYER_TYPE);
}

static void mediaPlayerList_init (MediaPlayerList *self)
{
    self->pPrivate = mediaPlayerList_get_instance_private (self);
    self->pPrivate->lPlayers = g_ptr_array_new_with_free_func (g_object_unref);
}

void mediaPlayerListAdd (MediaPlayerList *self, MediaPlayer *pPlayer)
{
    MediaPlayer *pPlayerRef = g_object_ref (pPlayer);
    g_ptr_array_add (self->pPrivate->lPlayers, pPlayerRef);
    g_signal_emit (self, m_lSignals[PLAYER_LIST_SIGNAL_ADDED], 0, pPlayer);
}

void mediaPlayerListRemove (MediaPlayerList *self, MediaPlayer *pPlayer)
{
    for (guint nIndex = 0; nIndex < self->pPrivate->lPlayers->len; nIndex++)
    {
        MediaPlayer *pCurrentPlayer = g_ptr_array_index (self->pPrivate->lPlayers, nIndex);

        if (pCurrentPlayer == pPlayer)
        {
            g_object_ref (pPlayer);
            g_ptr_array_remove_index (self->pPrivate->lPlayers, nIndex);
            g_signal_emit (self, m_lSignals[PLAYER_LIST_SIGNAL_REMOVED], 0, pPlayer);
            g_object_unref (pPlayer);

            return;
        }
    }
}

GPtrArray* mediaPlayerListGetPlayers (MediaPlayerList *self)
{
    return self->pPrivate->lPlayers;
}

MediaPlayerList* mediaPlayerList_new (void)
{
    MediaPlayerList *self = g_object_new (MEDIA_PLAYER_LIST_TYPE, NULL);
    self->pPrivate->dPlayers = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
    self->pPrivate->dBusNames = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
    self->pPrivate->pSettings = g_settings_new ("org.ayatana.appindicator.sound");
    g_signal_connect (self->pPrivate->pSettings, "changed::blacklisted-media-players", G_CALLBACK (onSettingsChanged), self);
    self->pPrivate->nWatcherId = busWatchNamespace (G_BUS_TYPE_SESSION, "org.mpris.MediaPlayer2", onNameAppeared, onNameVanished, self, NULL);

    return self;
}
