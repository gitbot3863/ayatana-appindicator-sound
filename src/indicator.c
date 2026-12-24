#include <glib/gi18n.h>
#include <ayatana/common/utils.h>
#include "indicator.h"

G_DEFINE_TYPE_WITH_PRIVATE (IndicatorSound, indicatorSound, G_TYPE_OBJECT)

typedef struct
{
    IndicatorSound *self;
    MediaPlayer *pPlayer;
    gulong nPlaylistsChangedId;
} PlayerMenuHandlers;

static GMenuItem* createSlider (const gchar *sLabel, const gchar *sAction, const gchar *sMinIconName, const gchar *sMaxIconName, gboolean bSyncAction)
{
    GMenuItem *pItem = g_menu_item_new (sLabel, sAction);
    g_menu_item_set_attribute (pItem, "x-ayatana-type", "s", "org.ayatana.indicator.slider");
    GIcon *pMinIcon = g_themed_icon_new_with_default_fallbacks (sMinIconName);
    GVariant *pMinIconVariant = g_icon_serialize (pMinIcon);
    g_object_unref (pMinIcon);
    g_menu_item_set_attribute_value (pItem, "min-icon", pMinIconVariant);
    g_variant_unref (pMinIconVariant);
    GIcon *pMaxIcon = g_themed_icon_new_with_default_fallbacks (sMaxIconName);
    GVariant *pMaxIconVariant = g_icon_serialize (pMaxIcon);
    g_object_unref (pMaxIcon);
    g_menu_item_set_attribute_value (pItem, "max-icon", pMaxIconVariant);
    g_variant_unref (pMaxIconVariant);
    g_menu_item_set_attribute (pItem, "min-value", "d", 0.0);
    g_menu_item_set_attribute (pItem, "max-value", "d", 1.0);
    g_menu_item_set_attribute (pItem, "step", "d", 0.01);
    g_menu_item_set_attribute (pItem, "digits", "y", (guchar) 2);

    if (bSyncAction)
    {
        g_menu_item_set_attribute (pItem, "x-ayatana-sync-action", "s", "indicator.volume-sync");
    }

    return pItem;
}

static gint findAction (GMenuModel *pModel, const gchar *sActionName)
{
    gint nItems = g_menu_model_get_n_items (pModel);

    for (gint nIndex = 0; nIndex < nItems; nIndex++)
    {
        gchar *sAction = NULL;
        gboolean bHasAction = g_menu_model_get_item_attribute (pModel, nIndex, "action", "s", &sAction);
        gint nActionComp = g_strcmp0 (sAction, sActionName);
        gboolean bMatches = bHasAction && nActionComp == 0;
        g_free (sAction);

        if (bMatches)
        {
            return nIndex;
        }
    }

    return -1;
}

static GSimpleAction* lookupAction (IndicatorSound *self, const gchar *sName)
{
    GAction *pAction = g_action_map_lookup_action (G_ACTION_MAP (self->pPrivate->pActions), sName);

    return pAction != NULL ? G_SIMPLE_ACTION (pAction) : NULL;
}

static gdouble getVolumePercent (IndicatorSound *self)
{
    VolumeControlVolume *pVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);
    gdouble fMaxVolume = optionsGetMaxVolume (self->pPrivate->pOptions);

    return fMaxVolume > 0.0 ? pVolume->fVolume / fMaxVolume : 0.0;
}

static gdouble getSafeVolume (IndicatorSound *self)
{
    guint nLoudVolume = optionsGetLoudVolume (self->pPrivate->pOptions);
    gdouble fSafeVolume = (gdouble) (nLoudVolume - PA_VOLUME_MUTED) / (gdouble) (PA_VOLUME_NORM - PA_VOLUME_MUTED);

    return fSafeVolume;
}

static void setVolume (IndicatorSound *self, gdouble fVolume, VolumeControlVolumeReasons eReason)
{
    gdouble fMaxVolume = optionsGetMaxVolume (self->pPrivate->pOptions);
    fVolume = CLAMP (fVolume, 0.0, fMaxVolume);

    gboolean bLimited = volumeWarningGetLimited (self->pPrivate->pVolumeWarning);

    if (bLimited)
    {
        gdouble fSafe = getSafeVolume (self);
        fVolume = MIN (fVolume, fSafe);
    }

    gboolean bWarningPending = volumeWarningCheckRequestedVolume (self->pPrivate->pVolumeWarning, fVolume);
    gboolean bWarningActive = volumeWarningGetActive (self->pPrivate->pVolumeWarning);

    if (bWarningPending && bWarningActive && eReason == VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER && self->pPrivate->pIndicator != NULL)
    {
        app_indicator_close_menu (self->pPrivate->pIndicator);
    }

    bLimited = volumeWarningGetLimited (self->pPrivate->pVolumeWarning);

    if (bLimited)
    {
        gdouble fSafe = getSafeVolume (self);
        fVolume = MIN (fVolume, fSafe);
    }

    if (bWarningPending)
    {
        VolumeControlVolume *pCurrentVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);
        gdouble fSafe = getSafeVolume (self);
        fVolume = MIN (fVolume, pCurrentVolume->fVolume);
        fVolume = MIN (fVolume, fSafe);
    }

    volumeControlSetVolumeClamp (self->pPrivate->pVolumeControl, fVolume, eReason);
}

static void updateIndicatorIcon (IndicatorSound *self)
{
    gboolean bReady = FALSE;
    g_object_get (self->pPrivate->pVolumeControl, "ready", &bReady, NULL);

    if (!bReady)
    {
        return;
    }

    VolumeControlVolume *pVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);
    gdouble fIconVolume = MIN (pVolume->fVolume, 1.0);
    gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);
    const gchar *sIconName = NULL;

    if (bMute || fIconVolume <= 0.0)
    {
        sIconName = self->pPrivate->bMuteBlocksSound ? "audio-volume-muted-blocking-panel" : "audio-volume-muted-panel";
    }
    else if (fIconVolume <= 0.3)
    {
        sIconName = "audio-volume-low-panel";
    }
    else if (fIconVolume <= 0.7)
    {
        sIconName = "audio-volume-medium-panel";
    }
    else
    {
        sIconName = "audio-volume-high-panel";
    }

    gchar *sAccessibleName = NULL;

    if (bMute)
    {
        sAccessibleName = g_strdup (_("Volume (muted)"));
    }
    else
    {
        gdouble fPercent = getVolumePercent (self);
        sAccessibleName = g_strdup_printf (_("Volume (%d%%)"), (gint) (fPercent * 100.0));
    }

    if (self->pPrivate->pIndicator != NULL)
    {
        app_indicator_set_icon (self->pPrivate->pIndicator, sIconName, sAccessibleName);
    }

    g_free (sAccessibleName);
}

static void updateNotification (IndicatorSound *self)
{
    gboolean bWarningActive = volumeWarningGetActive (self->pPrivate->pVolumeWarning);

    if (!bWarningActive)
    {
        VolumeControlActiveOutput eOutput = volumeControlGetActiveOutput (self->pPrivate->pVolumeControl);
        gdouble fPercent = getVolumePercent (self);
        gboolean bHigh = volumeWarningGetHighVolume (self->pPrivate->pVolumeWarning);
        notificationShowInfo (self->pPrivate->pNotification, eOutput, fPercent, bHigh);
    }
}

static void updateVolumeAction (IndicatorSound *self)
{
    GSimpleAction *pAction = lookupAction (self, "volume");

    if (pAction != NULL)
    {
        gdouble fPercent = getVolumePercent (self);
        GVariant *pPercent = g_variant_new_double (fPercent);
        g_simple_action_set_state (pAction, pPercent);
    }
}

static gboolean onSoundUnblocked (gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    self->pPrivate->bMuteBlocksSound = FALSE;
    self->pPrivate->nSoundWasBlockedTimeoutId = 0;
    updateIndicatorIcon (self);

    return G_SOURCE_REMOVE;
}

static void onVolumeNotify (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gint nReadyComp = g_strcmp0 (pSpec->name, "ready");
    gint nMuteComp = g_strcmp0 (pSpec->name, "mute");
    gint nPlayingComp = g_strcmp0 (pSpec->name, "is-playing");
    gint nVolumeComp = g_strcmp0 (pSpec->name, "volume");
    gint nMicComp = g_strcmp0 (pSpec->name, "mic-volume");

    if (nReadyComp == 0)
    {
        updateIndicatorIcon (self);
    }
    else if (nMuteComp == 0)
    {
        GSimpleAction *pMuteAction = lookupAction (self, "mute");
        gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);

        if (pMuteAction != NULL)
        {
            GVariant *pMuteState = g_variant_new_boolean (bMute);
            g_simple_action_set_state (pMuteAction, pMuteState);
        }

        updateIndicatorIcon (self);
    }
    else if (nPlayingComp == 0)
    {
        gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);

        if (!bMute)
        {
            self->pPrivate->bMuteBlocksSound = FALSE;
        }
        else
        {
            gboolean bIsPlaying = volumeControlGetIsPlaying (self->pPrivate->pVolumeControl);

            if (bIsPlaying)
            {
                self->pPrivate->bMuteBlocksSound = TRUE;
            }
            else if (self->pPrivate->bMuteBlocksSound)
            {
                if (self->pPrivate->nSoundWasBlockedTimeoutId != 0)
                {
                    g_source_remove (self->pPrivate->nSoundWasBlockedTimeoutId);
                }

                self->pPrivate->nSoundWasBlockedTimeoutId = g_timeout_add_seconds (5, onSoundUnblocked, self);
            }
        }

        updateIndicatorIcon (self);
    }
    else if (nVolumeComp == 0)
    {
        VolumeControlVolume *pVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);

        gboolean bVolumeLimited = volumeWarningGetLimited (self->pPrivate->pVolumeWarning);
        gdouble fSafe = getSafeVolume (self);

        if (bVolumeLimited && pVolume->fVolume > fSafe)
        {
            setVolume (self, pVolume->fVolume, pVolume->eReason);

            return;
        }

        updateVolumeAction (self);
        updateIndicatorIcon (self);

        if (pVolume->eReason == VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS || pVolume->eReason == VOLUME_CONTROL_VOLUME_REASONS_DEVICE_OUTPUT_CHANGE)
        {
            updateNotification (self);
        }
    }
    else if (nMicComp == 0)
    {
        GSimpleAction *pMicAction = lookupAction (self, "mic-volume");
        gdouble fMicVolume = volumeControlGetMicVolume (self->pPrivate->pVolumeControl);

        if (pMicAction != NULL)
        {
            GVariant *pMicState = g_variant_new_double (fMicVolume);
            g_simple_action_set_state (pMicAction, pMicState);
        }
    }
}

static void onActiveOutputChanged (VolumeControl *pVolumeControl G_GNUC_UNUSED, guint nOutput, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gboolean bHeadphones = FALSE;

    switch ((VolumeControlActiveOutput) nOutput)
    {
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES:
        case VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES:
        case VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES:
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES:
        {
            bHeadphones = TRUE;

            break;
        }
        default:
        {
            break;
        }
    }

    volumeWarningSetHeadphonesActive (self->pPrivate->pVolumeWarning, bHeadphones);
    updateIndicatorIcon (self);
    updateNotification (self);
}

static void showMicVolume (IndicatorSound *self, gboolean bShow)
{
    if (self->pPrivate->bGreeter || self->pPrivate->bMicVolumeShown == bShow)
    {
        return;
    }

    if (bShow)
    {
        GMenuItem *pItem = createSlider (_("Microphone Volume"), "indicator.mic-volume", "audio-input-microphone-low-zero", "audio-input-microphone-high", FALSE);
        g_menu_append_item (self->pPrivate->pVolumeSection, pItem);
        g_object_unref (pItem);
        self->pPrivate->bMicVolumeShown = TRUE;
    }
    else
    {
        gint nLocation = findAction (G_MENU_MODEL (self->pPrivate->pVolumeSection), "indicator.mic-volume");

        while (nLocation != -1)
        {
            g_menu_remove (self->pPrivate->pVolumeSection, nLocation);
            nLocation = findAction (G_MENU_MODEL (self->pPrivate->pVolumeSection), "indicator.mic-volume");
        }

        self->pPrivate->bMicVolumeShown = FALSE;
    }

}

static void indicatorSoundWarningNotify (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gint nActiveComp = g_strcmp0 (pSpec->name, "active");
    gint nHighVolumeComp = g_strcmp0 (pSpec->name, "high-volume");
    gint nLimitedComp = g_strcmp0 (pSpec->name, "limited");
    gboolean bActiveChanged = nActiveComp == 0;
    gboolean bHighVolumeChanged = nHighVolumeComp == 0;
    gboolean bLimitedChanged = nLimitedComp == 0;

    if (bActiveChanged)
    {
        gboolean bWarningActive = volumeWarningGetActive (self->pPrivate->pVolumeWarning);

        if (bWarningActive)
        {
            notificationClose (self->pPrivate->pNotification);
        }

        GSimpleAction *pAction = lookupAction (self, "volume-sync");

        self->pPrivate->nVolumeSyncNumber++;

        if (pAction != NULL)
        {
            GVariant *pVolumeSyncState = g_variant_new_uint64 (self->pPrivate->nVolumeSyncNumber);
            g_simple_action_set_state (pAction, pVolumeSyncState);
        }
    }

    if (bLimitedChanged)
    {
        VolumeControlVolume *pVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);
        gboolean bLimited = volumeWarningGetLimited (self->pPrivate->pVolumeWarning);
        gdouble fSafe = getSafeVolume (self);

        if (bLimited && pVolume->fVolume > fSafe)
        {
            setVolume (self, pVolume->fVolume, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
        }
    }

    if (bActiveChanged || bLimitedChanged)
    {
        updateVolumeAction (self);
    }

    if (bHighVolumeChanged)
    {
        updateNotification (self);
    }
}

static void onMaxVolume (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gint nMaxVolumeComp = g_strcmp0 (pSpec->name, "max-volume");

    if (nMaxVolumeComp == 0)
    {
        updateVolumeAction (self);
        updateIndicatorIcon (self);
        updateNotification (self);
    }
}

static void onMuteChangeState (GSimpleAction *pAction, GVariant *pValue, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gboolean bMute = g_variant_get_boolean (pValue);
    volumeControlSetMute (self->pPrivate->pVolumeControl, bMute);
    g_simple_action_set_state (pAction, pValue);
}

static void onMuteActivate (GSimpleAction *pAction, GVariant *pParameter, gpointer pUserData G_GNUC_UNUSED)
{
    gboolean bMute = FALSE;

    if (pParameter != NULL)
    {
         bMute = g_variant_get_boolean (pParameter);
    }

    GVariant *pMute = g_variant_new_boolean (bMute);
    g_simple_action_set_state (pAction, pMute);
    g_signal_emit_by_name (pAction, "change-state", pMute);
}

static void onVolumeChangeState (GSimpleAction *pAction, GVariant *pValue, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gdouble fVolume = g_variant_get_double (pValue);
    gdouble fMax = optionsGetMaxVolume (self->pPrivate->pOptions);
    gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);

    if (fVolume * fMax > 0.0 && bMute)
    {
        volumeControlSetMute (self->pPrivate->pVolumeControl, FALSE);
    }

    setVolume (self, fVolume * fMax, VOLUME_CONTROL_VOLUME_REASONS_MENU_SLIDER);
    fVolume = getVolumePercent (self);
    GVariant *pVolume = g_variant_new_double (fVolume);
    g_simple_action_set_state (pAction, pVolume);
}

static void activateScroll (IndicatorSound *self, gint nDirection)
{
    gboolean bWarningActive = volumeWarningGetActive (self->pPrivate->pVolumeWarning);

    if (bWarningActive)
    {
        volumeWarningUserKeypress (self->pPrivate->pVolumeWarning, nDirection > 0 ? VOLUME_WARNING_KEY_VOLUME_UP : VOLUME_WARNING_KEY_VOLUME_DOWN);
    }
    else
    {
        VolumeControlVolume *pVolume = volumeControlGetVolume (self->pPrivate->pVolumeControl);
        gdouble fNewVolume = pVolume->fVolume + (0.02 * nDirection);
        gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);

        if (fNewVolume > 0.0 && bMute)
        {
            volumeControlSetMute (self->pPrivate->pVolumeControl, FALSE);
        }

        setVolume (self, fNewVolume, VOLUME_CONTROL_VOLUME_REASONS_USER_KEYPRESS);
    }
}

static void onScrollEvent (AppIndicator *pIndicator G_GNUC_UNUSED, gint nDelta, gint nDirection, gpointer pUserData)
{
    gint nScroll = 0;

    switch (nDirection)
    {
        case 0:
        {
            nScroll = ABS (nDelta);

            break;
        }
        case 1:
        {
            nScroll = -ABS (nDelta);

            break;
        }
        default:
        {
            return;
        }
    }

    activateScroll (INDICATOR_SOUND (pUserData), nScroll);
}

static void onVolumeActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter, gpointer pUserData)
{
    gint32 nDirection = g_variant_get_int32 (pParameter);
    activateScroll (INDICATOR_SOUND (pUserData), nDirection);
}

static void onMicVolumeChangeState (GSimpleAction *pAction, GVariant *pValue, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gdouble fVolume = g_variant_get_double (pValue);
    volumeControlSetMicVolume (self->pPrivate->pVolumeControl, fVolume);
    g_simple_action_set_state (pAction, pValue);
}

static void onSettingsActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter G_GNUC_UNUSED, gpointer pUserData G_GNUC_UNUSED)
{
    const gchar *sProgram = NULL;
    const gchar *sArguments = "";
    gboolean bXfce = ayatana_common_utils_is_xfce ();
    gboolean bMate = ayatana_common_utils_is_mate ();
    gboolean bBudgie = ayatana_common_utils_is_budgie ();

    if (bXfce)
    {
        sProgram = "pavucontrol";
    }
    else if (bMate)
    {
        sProgram = "mate-volume-control";
    }
    else if (bBudgie)
    {
        sProgram = "gnome-control-center";
        sArguments = "sound";
    }
    else
    {
        ayatana_common_utils_zenity_warning ("dialog-warning", _("Unsupported desktop environment"), _("The Ayatana Sound Appindicator does not support opening sound settings on this desktop environment."));

        return;
    }

    ayatana_common_utils_execute_command_warn (sProgram, sArguments);
}

static GVariant* playbackState (MediaPlayer *pPlayer)
{
    const gchar *sState = mediaPlayerGetState (pPlayer);
    GVariant *pState = g_variant_new_string (sState != NULL ? sState : "Paused");

    return pState;
}

static GVariant* playerState (MediaPlayer *pPlayer)
{
    GVariantBuilder cBuilder;
    g_variant_builder_init (&cBuilder, G_VARIANT_TYPE_VARDICT);
    gboolean bIsRunning = mediaPlayerGetIsRunning (pPlayer);
    GVariant *pRunning = g_variant_new_boolean (bIsRunning);
    g_variant_builder_add (&cBuilder, "{sv}", "running", pRunning);
    const gchar *sState = mediaPlayerGetState (pPlayer);
    GVariant *pState = g_variant_new_string (sState != NULL ? sState : "");
    g_variant_builder_add (&cBuilder, "{sv}", "state", pState);
    MediaPlayerTrack *pTrack = mediaPlayerGetCurrentTrack (pPlayer);

    if (pTrack != NULL)
    {
        GVariant *pTitle = g_variant_new_string (pTrack->sTitle != NULL ? pTrack->sTitle : "");
        g_variant_builder_add (&cBuilder, "{sv}", "title", pTitle);
        GVariant *pArtist = g_variant_new_string (pTrack->sArtist != NULL ? pTrack->sArtist : "");
        g_variant_builder_add (&cBuilder, "{sv}", "artist", pArtist);
        GVariant *pAlbum = g_variant_new_string (pTrack->sAlbum != NULL ? pTrack->sAlbum : "");
        g_variant_builder_add (&cBuilder, "{sv}", "album", pAlbum);
        GVariant *pArt = g_variant_new_string (pTrack->sArtUrl != NULL ? pTrack->sArtUrl : "");
        g_variant_builder_add (&cBuilder, "{sv}", "art-url", pArt);
    }

    GVariant *pPlayerState = g_variant_builder_end (&cBuilder);

    return pPlayerState;
}

static void onPlayerActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter G_GNUC_UNUSED, gpointer pUserData)
{
    mediaPlayerActivate (MEDIA_PLAYER (pUserData));
}

static void onPlayActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter G_GNUC_UNUSED, gpointer pUserData)
{
    mediaPlayerPlayPause (MEDIA_PLAYER (pUserData));
}

static void onNextActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter G_GNUC_UNUSED, gpointer pUserData)
{
    mediaPlayerNext (MEDIA_PLAYER (pUserData));
}

static void onPreviousActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter G_GNUC_UNUSED, gpointer pUserData)
{
    mediaPlayerPrevious (MEDIA_PLAYER (pUserData));
}

static void onPlaylistActivate (GSimpleAction *pAction G_GNUC_UNUSED, GVariant *pParameter, gpointer pUserData)
{
    const gchar *sPlaylist = g_variant_get_string (pParameter, NULL);
    mediaPlayerActivatePlaylistByName (MEDIA_PLAYER (pUserData), sPlaylist);
}

static gboolean onPlayerActionsIdle (gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);

    if (self->pPrivate->pPlayers != NULL)
    {
        GPtrArray *lPlayers = mediaPlayerListGetPlayers (self->pPrivate->pPlayers);

        for (guint nIndex = 0; nIndex < lPlayers->len; nIndex++)
        {
            MediaPlayer *pPlayer = g_ptr_array_index (lPlayers, nIndex);
            const gchar *sId = mediaPlayerGetId (pPlayer);
            GSimpleAction *pAction = lookupAction (self, sId);

            if (pAction != NULL)
            {
                GVariant *pState = playerState (pPlayer);
                g_simple_action_set_state (pAction, pState);
                gboolean bRaise = mediaPlayerGetCanRaise (pPlayer);
                g_simple_action_set_enabled (pAction, bRaise);
            }

            gchar *sActionName = g_strdup_printf ("play.%s", sId);
            pAction = lookupAction (self, sActionName);

            if (pAction != NULL)
            {
                GVariant *pState = playbackState (pPlayer);
                g_simple_action_set_state (pAction, pState);
                gboolean bDoPlay = mediaPlayerGetCanDoPlay (pPlayer);
                g_simple_action_set_enabled (pAction, bDoPlay);
            }

            g_free (sActionName);
            sActionName = g_strdup_printf ("next.%s", sId);
            pAction = lookupAction (self, sActionName);

            if (pAction != NULL)
            {
                gboolean bDoNext = mediaPlayerGetCanDoNext (pPlayer);
                g_simple_action_set_enabled (pAction, bDoNext);
            }

            g_free (sActionName);
            sActionName = g_strdup_printf ("previous.%s", sId);
            pAction = lookupAction (self, sActionName);

            if (pAction != NULL)
            {
                gboolean bDoPrev = mediaPlayerGetCanDoPrev (pPlayer);
                g_simple_action_set_enabled (pAction, bDoPrev);
            }

            g_free (sActionName);
        }
    }

    self->pPrivate->nPlayerActionUpdateId = 0;

    return G_SOURCE_REMOVE;
}

static void playerHandlersFree (gpointer pData)
{
    PlayerMenuHandlers *pHandlers = pData;

    if (pHandlers == NULL)
    {
        return;
    }

    if (pHandlers->pPlayer != NULL)
    {
        if (pHandlers->nPlaylistsChangedId != 0)
        {
            g_signal_handler_disconnect (pHandlers->pPlayer, pHandlers->nPlaylistsChangedId);
        }

        g_object_unref (pHandlers->pPlayer);
    }

    g_free (pHandlers);
}

static gint findPlayerSection (IndicatorSound *self, MediaPlayer *pPlayer)
{
    gint nItems = g_menu_model_get_n_items (G_MENU_MODEL (self->pPrivate->pMenu));
    const gchar *sPlayerId = mediaPlayerGetId (pPlayer);
    gchar *sActionName = g_strdup_printf ("indicator.%s", sPlayerId);
    gint nIndex = -1;

    for (gint nItem = 0; nItem < nItems; nItem++)
    {
        GMenuModel *pSection = g_menu_model_get_item_link (G_MENU_MODEL (self->pPrivate->pMenu), nItem, G_MENU_LINK_SECTION);

        if (pSection != NULL)
        {
            gchar *sAction = NULL;
            gboolean bHasAction = g_menu_model_get_item_attribute (pSection, 0, "action", "s", &sAction);
            g_object_unref (pSection);
            gint nActionComp = g_strcmp0 (sAction, sActionName);
            g_free (sAction);

            if (bHasAction && nActionComp == 0)
            {
                nIndex = nItem;

                break;
            }
        }
    }

    g_free (sActionName);

    return nIndex;
}

static void removePlayerSection (IndicatorSound *self, MediaPlayer *pPlayer)
{
    gint nIndex = findPlayerSection (self, pPlayer);

    if (nIndex >= 0)
    {
        g_menu_remove (self->pPrivate->pMenu, nIndex);
    }
}

static void updatePlaylists (IndicatorSound *self, MediaPlayer *pPlayer)
{
    gint nIndex = findPlayerSection (self, pPlayer);

    if (nIndex < 0)
    {
        return;
    }

    GMenuModel *pModel = g_menu_model_get_item_link (G_MENU_MODEL (self->pPrivate->pMenu), nIndex, G_MENU_LINK_SECTION);

    if (pModel == NULL || !G_IS_MENU (pModel))
    {
        g_clear_object (&pModel);

        return;
    }

    GMenu *pSection = G_MENU (pModel);
    gint nItems = g_menu_model_get_n_items (G_MENU_MODEL (pSection));
    gboolean bIsRunning = mediaPlayerGetIsRunning (pPlayer);

    if (nItems == 3)
    {
        g_menu_remove (pSection, 2);
    }

    if (!bIsRunning)
    {
        g_object_unref (pModel);

        return;
    }

    guint nPlaylists = mediaPlayerGetNumPlaylists (pPlayer);

    if (nPlaylists == 0)
    {
        g_object_unref (pModel);

        return;
    }

    GMenu *pPlaylistSection = g_menu_new ();

    for (guint nPlaylist = 0; nPlaylist < nPlaylists; nPlaylist++)
    {
        const gchar *sPlaylistId = mediaPlayerGetPlaylistId (pPlayer, nPlaylist);
        const gchar *sPlaylistName = mediaPlayerGetPlaylistName (pPlayer, nPlaylist);
        const gchar *sPlayer = mediaPlayerGetId (pPlayer);
        gchar *sAction = g_strdup_printf ("indicator.play-playlist.%s::%s", sPlayer, sPlaylistId);
        g_menu_append (pPlaylistSection, sPlaylistName, sAction);
        g_free (sAction);
    }

    GMenu *pSubmenu = g_menu_new ();
    g_menu_append_section (pSubmenu, NULL, G_MENU_MODEL (pPlaylistSection));
    g_menu_append_submenu (pSection, _("Choose Playlist"), G_MENU_MODEL (pSubmenu));
    g_object_unref (pSubmenu);
    g_object_unref (pPlaylistSection);
    g_object_unref (pModel);
}

static void onPlaylistsChanged (MediaPlayer *pPlayer, gpointer pUserData)
{
    PlayerMenuHandlers *pHandlers = pUserData;
    updatePlaylists (pHandlers->self, pPlayer);
}

static void updatePlayers (IndicatorSound *self)
{
    if (self->pPrivate->bGreeter || self->pPrivate->pPlayers == NULL)
    {
        return;
    }

    GPtrArray *lPlayers = mediaPlayerListGetPlayers (self->pPrivate->pPlayers);

    for (guint nIndex = 0; nIndex < lPlayers->len; nIndex++)
    {
        MediaPlayer *pPlayer = g_ptr_array_index (lPlayers, nIndex);
        const gchar *sState = mediaPlayerGetState (pPlayer);
        gboolean bRunning = mediaPlayerGetIsRunning (pPlayer);
        gint nPlayingComp = g_strcmp0 (sState, "Playing");
        gint nPausedComp = g_strcmp0 (sState, "Paused");
        gint nSection = findPlayerSection (self, pPlayer);

        if (!(bRunning && (nPlayingComp == 0 || nPausedComp == 0)))
        {
            if (nSection >= 0)
            {
                removePlayerSection (self, pPlayer);
            }

            continue;
        }

        if (nSection < 0)
        {
            GMenu *pSection = g_menu_new ();
            GIcon *pIcon = mediaPlayerGetIcon (pPlayer);
            GIcon *pFallbackIcon = NULL;
            GVariant *pIconValue = NULL;
            GMenuItem *pItem = NULL;
            GMenuItem *pControls = NULL;
            const gchar *sId = mediaPlayerGetId (pPlayer);
            gchar *sAction = g_strdup_printf ("indicator.%s", sId);

            if (pIcon == NULL)
            {
                pFallbackIcon = g_themed_icon_new_with_default_fallbacks ("application-default-icon");
                pIcon = pFallbackIcon;
            }

            const gchar *sName = mediaPlayerGetName (pPlayer);
            pItem = g_menu_item_new (sName, sAction);
            g_free (sAction);
            g_menu_item_set_attribute (pItem, "x-ayatana-type", "s", "org.ayatana.indicator.media-player");
            pIconValue = g_icon_serialize (pIcon);
            g_menu_item_set_attribute_value (pItem, "icon", pIconValue);
            g_variant_unref (pIconValue);
            g_menu_append_item (pSection, pItem);
            g_object_unref (pItem);

            pControls = g_menu_item_new (NULL, NULL);
            g_menu_item_set_attribute (pControls, "x-ayatana-type", "s", "org.ayatana.indicator.playback-item");
            sAction = g_strdup_printf ("play.%s", sId);
            g_menu_item_set_attribute (pControls, "x-ayatana-play-action", "s", sAction);
            g_free (sAction);
            sAction = g_strdup_printf ("next.%s", sId);
            g_menu_item_set_attribute (pControls, "x-ayatana-next-action", "s", sAction);
            g_free (sAction);
            sAction = g_strdup_printf ("previous.%s", sId);
            g_menu_item_set_attribute (pControls, "x-ayatana-previous-action", "s", sAction);
            g_free (sAction);
            g_menu_insert_item (pSection, 1, pControls);
            g_object_unref (pControls);

            if (!self->pPrivate->bGreeter)
            {
                gint nItemCount = g_menu_model_get_n_items (G_MENU_MODEL (self->pPrivate->pMenu));
                gint nPosition = nItemCount - 1;
                g_menu_insert_section (self->pPrivate->pMenu, nPosition, NULL, G_MENU_MODEL (pSection));
            }
            else
            {
                g_menu_append_section (self->pPrivate->pMenu, NULL, G_MENU_MODEL (pSection));
            }

            g_object_unref (pSection);
            g_clear_object (&pFallbackIcon);
        }

        updatePlaylists (self, pPlayer);
    }
}

static void addAction (IndicatorSound *self, GSimpleAction *pAction)
{
    g_action_map_add_action (G_ACTION_MAP (self->pPrivate->pActions), G_ACTION (pAction));
    g_object_unref (pAction);
}

static void onPlayerNotify (GObject *pObject, GParamSpec *pSpec, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    MediaPlayer *pPlayer = MEDIA_PLAYER (pObject);
    const gchar *sPlayer = mediaPlayerGetId (pPlayer);
    gchar *sPlayActionName = g_strdup_printf ("play.%s", sPlayer);
    GSimpleAction *pPlayAction = lookupAction (self, sPlayActionName);
    gint nStateComp = g_strcmp0 (pSpec->name, "state");
    gint nRunningComp = g_strcmp0 (pSpec->name, "is-running");

    if (pPlayAction != NULL && nStateComp == 0)
    {
        GVariant *pState = playbackState (pPlayer);
        g_simple_action_set_state (pPlayAction, pState);
    }

    if (nStateComp == 0 || nRunningComp == 0)
    {
        updatePlayers (self);
    }

    if (self->pPrivate->nPlayerActionUpdateId == 0)
    {
        self->pPrivate->nPlayerActionUpdateId = g_idle_add (onPlayerActionsIdle, self);
    }

    g_free (sPlayActionName);
}

static void onPlayerAdded (MediaPlayerList *pPlayerList G_GNUC_UNUSED, MediaPlayer *pPlayer, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);

    const gchar *sId = mediaPlayerGetId (pPlayer);
    gchar *sName = g_strdup (sId);
    GVariant *pPlayerState = playerState (pPlayer);
    GSimpleAction *pAction = g_simple_action_new_stateful (sName, NULL, pPlayerState);
    gboolean bRaise = mediaPlayerGetCanRaise (pPlayer);
    g_simple_action_set_enabled (pAction, bRaise);
    g_signal_connect_object (pAction, "activate", G_CALLBACK (onPlayerActivate), pPlayer, 0);
    addAction (self, pAction);
    g_free (sName);

    sName = g_strdup_printf ("play.%s", sId);
    GVariant *pPlaybackState = playbackState (pPlayer);
    pAction = g_simple_action_new_stateful (sName, NULL, pPlaybackState);
    gboolean bPlay = mediaPlayerGetCanDoPlay (pPlayer);
    g_simple_action_set_enabled (pAction, bPlay);
    g_signal_connect_object (pAction, "activate", G_CALLBACK (onPlayActivate), pPlayer, 0);
    addAction (self, pAction);
    g_free (sName);

    sName = g_strdup_printf ("next.%s", sId);
    pAction = g_simple_action_new (sName, NULL);
    gboolean bNext = mediaPlayerGetCanDoNext (pPlayer);
    g_simple_action_set_enabled (pAction, bNext);
    g_signal_connect_object (pAction, "activate", G_CALLBACK (onNextActivate), pPlayer, 0);
    addAction (self, pAction);
    g_free (sName);

    sName = g_strdup_printf ("previous.%s", sId);
    pAction = g_simple_action_new (sName, NULL);
    gboolean bPrev = mediaPlayerGetCanDoPrev (pPlayer);
    g_simple_action_set_enabled (pAction, bPrev);
    g_signal_connect_object (pAction, "activate", G_CALLBACK (onPreviousActivate), pPlayer, 0);
    addAction (self, pAction);
    g_free (sName);

    sName = g_strdup_printf ("play-playlist.%s", sId);
    pAction = g_simple_action_new (sName, G_VARIANT_TYPE_STRING);
    g_signal_connect_object (pAction, "activate", G_CALLBACK (onPlaylistActivate), pPlayer, 0);
    addAction (self, pAction);
    g_free (sName);

    g_signal_connect_object (pPlayer, "notify", G_CALLBACK (onPlayerNotify), self, 0);
    gboolean bHasPlayerMenuHandlers = g_hash_table_contains (self->pPrivate->pPlayerMenuHandlers, pPlayer);

    if (!self->pPrivate->bGreeter && !bHasPlayerMenuHandlers)
    {
        PlayerMenuHandlers *pHandlers = g_new0 (PlayerMenuHandlers, 1);
        pHandlers->self = self;
        pHandlers->pPlayer = g_object_ref (pPlayer);
        pHandlers->nPlaylistsChangedId = g_signal_connect (pPlayer, "playlists-changed", G_CALLBACK (onPlaylistsChanged), pHandlers);
        g_hash_table_insert (self->pPrivate->pPlayerMenuHandlers, pPlayer, pHandlers);
        updatePlayers (self);
    }
}

static void onPlayerRemoved (MediaPlayerList *pPlayerList G_GNUC_UNUSED, MediaPlayer *pPlayer, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gchar *lNames[5] = {NULL, NULL, NULL, NULL, NULL};
    const gchar *sId = mediaPlayerGetId (pPlayer);
    lNames[0] = g_strdup (sId);
    lNames[1] = g_strdup_printf ("play.%s", sId);
    lNames[2] = g_strdup_printf ("next.%s", sId);
    lNames[3] = g_strdup_printf ("previous.%s", sId);
    lNames[4] = g_strdup_printf ("play-playlist.%s", sId);

    for (guint nIndex = 0; nIndex < G_N_ELEMENTS (lNames); nIndex++)
    {
        g_action_map_remove_action (G_ACTION_MAP (self->pPrivate->pActions), lNames[nIndex]);
        g_free (lNames[nIndex]);
    }

    g_signal_handlers_disconnect_by_data (pPlayer, self);

    if (!self->pPrivate->bGreeter)
    {
        removePlayerSection (self, pPlayer);
        g_hash_table_remove (self->pPrivate->pPlayerMenuHandlers, pPlayer);
        updatePlayers (self);
    }
}

static void createAction (IndicatorSound *self, const gchar *sName, const GVariantType *pParameterType, GVariant *pInitialState)
{
    GSimpleAction *pAction = NULL;

    if (pInitialState != NULL)
    {
        pAction = g_simple_action_new_stateful (sName, pParameterType, pInitialState);
    }
    else
    {
        pAction = g_simple_action_new (sName, pParameterType);
    }

    addAction (self, pAction);
}

static void onUpdateVolumeSlider (IndicatorSound *self, VolumeControlActiveOutput eOutput)
{
    g_return_if_fail (IS_INDICATOR_SOUND (self));

    const gchar *sLabel = NULL;
    gint nIndex = findAction (G_MENU_MODEL (self->pPrivate->pVolumeSection), "indicator.volume");

    if (nIndex == -1)
    {
        return;
    }

    switch (eOutput)
    {
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES:
        {
            sLabel = _("Volume (Headphones)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_SPEAKER:
        {
            sLabel = _("Volume (Bluetooth)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_USB_SPEAKER:
        {
            sLabel = _("Volume (USB)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_SPEAKER:
        {
            sLabel = _("Volume (HDMI)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES:
        {
            sLabel = _("Volume (Bluetooth headphones)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES:
        {
            sLabel = _("Volume (USB headphones)");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES:
        {
            sLabel = _("Volume (HDMI headphones)");

            break;
        }
        default:
        {
            sLabel = _("Volume");

            break;
        }
    }

    GMenuItem *pItem = createSlider (sLabel, "indicator.volume(0)", "audio-volume-low-zero", "audio-volume-high", TRUE);
    g_menu_remove (self->pPrivate->pVolumeSection, nIndex);
    g_menu_insert_item (self->pPrivate->pVolumeSection, nIndex, pItem);
    g_object_unref (pItem);
}

static void onActiveMicNotify (GObject *pObject G_GNUC_UNUSED, GParamSpec *pSpec G_GNUC_UNUSED, gpointer pUserData)
{
    IndicatorSound *self = INDICATOR_SOUND (pUserData);
    gboolean bActive = volumeControlGetActiveMic (self->pPrivate->pVolumeControl);
    showMicVolume (self, bActive);
}

static void indicatorSound_init (IndicatorSound *self)
{
    self->pPrivate = indicatorSound_get_instance_private (self);

    const gchar *sUser = g_get_user_name ();
    gint nUserComp = g_strcmp0 (sUser, "lightdm");
    self->pPrivate->bGreeter = (nUserComp == 0);
    self->pPrivate->pActions = g_simple_action_group_new ();
    self->pPrivate->pNotification = notification_new (NOTIFICATION_KIND_INFO);

    createAction (self, "desktop-settings", NULL, NULL);
    GVariant *pMute = g_variant_new_boolean (FALSE);
    createAction (self, "mute", G_VARIANT_TYPE_BOOLEAN, pMute);
    GVariant *pVolume = g_variant_new_double (0.0);
    createAction (self, "volume", G_VARIANT_TYPE_INT32, pVolume);
    GVariant *pMicVolume = g_variant_new_double (0.0);
    createAction (self, "mic-volume", NULL, pMicVolume);
    GVariant *pVolumeSync = g_variant_new_uint64 (0);
    createAction (self, "volume-sync", NULL, pVolumeSync);

    GSimpleAction *pAction = lookupAction (self, "desktop-settings");
    g_signal_connect (pAction, "activate", G_CALLBACK (onSettingsActivate), self);
    pAction = lookupAction (self, "mute");
    g_signal_connect (pAction, "activate", G_CALLBACK (onMuteActivate), self);
    g_signal_connect (pAction, "change-state", G_CALLBACK (onMuteChangeState), self);
    pAction = lookupAction (self, "volume");
    g_signal_connect (pAction, "activate", G_CALLBACK (onVolumeActivate), self);
    g_signal_connect (pAction, "change-state", G_CALLBACK (onVolumeChangeState), self);
    pAction = lookupAction (self, "mic-volume");
    g_signal_connect (pAction, "change-state", G_CALLBACK (onMicVolumeChangeState), self);
}

void indicatorSoundSetDependencies (IndicatorSound *self, MediaPlayerList *pPlayerList, VolumeControl *pVolumeControl, Options *pOptions, VolumeWarning *pVolumeWarning)
{
    g_return_if_fail (IS_INDICATOR_SOUND (self));
    g_return_if_fail (pPlayerList == NULL || IS_MEDIA_PLAYER_LIST (pPlayerList));
    g_return_if_fail (IS_VOLUME_CONTROL (pVolumeControl));
    g_return_if_fail (IS_OPTIONS (pOptions));
    g_return_if_fail (IS_VOLUME_WARNING (pVolumeWarning));
    g_return_if_fail (!self->pPrivate->bDependenciesInitialized);

    self->pPrivate->pPlayers = NULL;

    if (pPlayerList != NULL)
    {
        self->pPrivate->pPlayers = g_object_ref (pPlayerList);
    }

    self->pPrivate->pVolumeControl = g_object_ref (pVolumeControl);
    self->pPrivate->pOptions = g_object_ref (pOptions);
    self->pPrivate->pVolumeWarning = g_object_ref (pVolumeWarning);

    g_return_if_fail (self->pPrivate->pOptions != NULL);
    g_return_if_fail (self->pPrivate->pVolumeControl != NULL);
    g_return_if_fail (self->pPrivate->pVolumeWarning != NULL);
    g_return_if_fail (!self->pPrivate->bDependenciesInitialized);

    volumeControlSetOptions (self->pPrivate->pVolumeControl, self->pPrivate->pOptions);
    self->pPrivate->pMenu = g_menu_new ();
    self->pPrivate->pVolumeSection = g_menu_new ();
    self->pPrivate->pPlayerMenuHandlers = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, playerHandlersFree);

    GMenuItem *pItem = NULL;

    if (!self->pPrivate->bGreeter)
    {
        pItem = g_menu_item_new (_("Mute"), "indicator.mute(true)");
        g_menu_item_set_attribute (pItem, "x-ayatana-type", "s", "org.ayatana.indicator.switch");
        g_menu_append_item (self->pPrivate->pVolumeSection, pItem);
        g_object_unref (pItem);
    }

    pItem = createSlider (_("Volume"), "indicator.volume(0)", "audio-volume-low-zero", "audio-volume-high", TRUE);
    g_menu_append_item (self->pPrivate->pVolumeSection, pItem);
    g_object_unref (pItem);
    g_menu_append_section (self->pPrivate->pMenu, NULL, G_MENU_MODEL (self->pPrivate->pVolumeSection));

    if (!self->pPrivate->bGreeter)
    {
        GMenu *pSettingsSection = g_menu_new ();
        g_menu_append (pSettingsSection, _("Sound Settings..."), "indicator.desktop-settings");
        g_menu_append_section (self->pPrivate->pMenu, NULL, G_MENU_MODEL (pSettingsSection));
        g_object_unref (pSettingsSection);
    }

    g_signal_connect (self->pPrivate->pOptions, "notify::max-volume", G_CALLBACK (onMaxVolume), self);
    g_signal_connect (self->pPrivate->pVolumeWarning, "notify", G_CALLBACK (indicatorSoundWarningNotify), self);
    g_signal_connect (self->pPrivate->pVolumeControl, "notify", G_CALLBACK (onVolumeNotify), self);
    self->pPrivate->nActiveOutputHandler = g_signal_connect (self->pPrivate->pVolumeControl, "active-output-changed", G_CALLBACK (onActiveOutputChanged), self);

    GSimpleAction *pAction = lookupAction (self, "mute");
    gboolean bMute = volumeControlGetMute (self->pPrivate->pVolumeControl);
    GVariant *pMute = g_variant_new_boolean (bMute);
    g_simple_action_set_state (pAction, pMute);
    pAction = lookupAction (self, "volume");
    gdouble fVolume = getVolumePercent (self);
    GVariant *pVolume = g_variant_new_double (fVolume);
    g_simple_action_set_state (pAction, pVolume);
    pAction = lookupAction (self, "mic-volume");
    gdouble fMicVolume = volumeControlGetMicVolume (self->pPrivate->pVolumeControl);
    GVariant *pMicVolume = g_variant_new_double (fMicVolume);
    g_simple_action_set_state (pAction, pMicVolume);
    GSimpleAction *pVolumeAction = lookupAction (self, "volume");
    g_object_bind_property (self->pPrivate->pVolumeControl, "ready", pVolumeAction, "enabled", G_BINDING_SYNC_CREATE);
    GSimpleAction *pMicVolumeAction = lookupAction (self, "mic-volume");
    g_object_bind_property (self->pPrivate->pVolumeControl, "ready", pMicVolumeAction, "enabled", G_BINDING_SYNC_CREATE);

    gboolean bActiveMic = volumeControlGetActiveMic (self->pPrivate->pVolumeControl);
    showMicVolume (self, bActiveMic);
    g_signal_connect (self->pPrivate->pVolumeControl, "notify::active-mic", G_CALLBACK (onActiveMicNotify), self);
    g_signal_connect_swapped (self->pPrivate->pVolumeControl, "active-output-changed", G_CALLBACK (onUpdateVolumeSlider), self);

    if (self->pPrivate->pPlayers != NULL)
    {
        self->pPrivate->nPlayersAddedHandler = g_signal_connect (self->pPrivate->pPlayers, "player-added", G_CALLBACK (onPlayerAdded), self);
        self->pPrivate->nPlayersRemovedHandler = g_signal_connect (self->pPrivate->pPlayers, "player-removed", G_CALLBACK (onPlayerRemoved), self);
        GPtrArray *lPlayers = mediaPlayerListGetPlayers (self->pPrivate->pPlayers);

        for (guint nIndex = 0; nIndex < lPlayers->len; nIndex++)
        {
            MediaPlayer *pPlayer = g_ptr_array_index (lPlayers, nIndex);
            onPlayerAdded (self->pPrivate->pPlayers, pPlayer, self);
        }
    }

    self->pPrivate->bDependenciesInitialized = TRUE;
    updateIndicatorIcon (self);
}

void indicatorSoundStart (IndicatorSound *self)
{
    g_return_if_fail (IS_INDICATOR_SOUND (self));
    g_return_if_fail (!self->pPrivate->bDependenciesInitialized);

    self->pPrivate->bNotifyInitialized = notify_init ("ayatana-appindicator-sound");
    Options *pOptions = options_new ();
    self->pPrivate->pPulseMainloop = pa_glib_mainloop_new (NULL);
    AccountsServiceAccess *pAccountsServiceAccess = accountsServiceAccess_new ();
    VolumeControl *pVolumeControl = volumeControlPulse_new (pOptions, self->pPrivate->pPulseMainloop, pAccountsServiceAccess);
    g_object_unref (pAccountsServiceAccess);
    VolumeWarning *pVolumeWarning = volumeWarningPulse_new (pOptions, pVolumeControl, self->pPrivate->pPulseMainloop);
    MediaPlayerList *pPlayers = mediaPlayerList_new ();

    indicatorSoundSetDependencies (self, pPlayers, pVolumeControl, pOptions, pVolumeWarning);

    g_object_unref (pPlayers);
    g_object_unref (pVolumeWarning);
    g_object_unref (pVolumeControl);
    g_object_unref (pOptions);

    self->pPrivate->pIndicator = app_indicator_new ("ayatana-appindicator-sound", "audio-volume-high-panel", APP_INDICATOR_CATEGORY_HARDWARE);
    GMenuModel *pMenu = indicatorSoundGetMenu (self);
    app_indicator_set_menu (self->pPrivate->pIndicator, G_MENU (pMenu));
    GActionGroup *pActions = indicatorSoundGetActions (self);
    app_indicator_set_actions (self->pPrivate->pIndicator, G_SIMPLE_ACTION_GROUP (pActions));
    app_indicator_set_tooltip (self->pPrivate->pIndicator, NULL, NULL, _("Sound settings and media player controls"));
    app_indicator_set_title (self->pPrivate->pIndicator, _("Sound"));
    g_signal_connect (self->pPrivate->pIndicator, "scroll-event", G_CALLBACK (onScrollEvent), self);
    updateIndicatorIcon (self);
    app_indicator_set_status (self->pPrivate->pIndicator, APP_INDICATOR_STATUS_ACTIVE);
    app_indicator_set_ordering_index (self->pPrivate->pIndicator, 30);
}

GMenuModel* indicatorSoundGetMenu (IndicatorSound *self)
{
    g_return_val_if_fail (IS_INDICATOR_SOUND (self), NULL);

    return self->pPrivate->pMenu != NULL ? G_MENU_MODEL (self->pPrivate->pMenu) : NULL;
}

GActionGroup* indicatorSoundGetActions (IndicatorSound *self)
{
    g_return_val_if_fail (IS_INDICATOR_SOUND (self), NULL);

    return G_ACTION_GROUP (self->pPrivate->pActions);
}

static void onDispose (GObject *pObject)
{
    IndicatorSound *self = INDICATOR_SOUND (pObject);

    if (self->pPrivate->nPlayerActionUpdateId != 0)
    {
        g_source_remove (self->pPrivate->nPlayerActionUpdateId);
        self->pPrivate->nPlayerActionUpdateId = 0;
    }

    if (self->pPrivate->nSoundWasBlockedTimeoutId != 0)
    {
        g_source_remove (self->pPrivate->nSoundWasBlockedTimeoutId);
        self->pPrivate->nSoundWasBlockedTimeoutId = 0;
    }

    if (self->pPrivate->pPlayers != NULL)
    {
        if (self->pPrivate->nPlayersAddedHandler != 0)
        {
            g_signal_handler_disconnect (self->pPrivate->pPlayers, self->pPrivate->nPlayersAddedHandler);
        }

        if (self->pPrivate->nPlayersRemovedHandler != 0)
        {
            g_signal_handler_disconnect (self->pPrivate->pPlayers, self->pPrivate->nPlayersRemovedHandler);
        }
    }

    if (self->pPrivate->pVolumeControl != NULL)
    {
        g_signal_handlers_disconnect_by_data (self->pPrivate->pVolumeControl, self);
    }

    if (self->pPrivate->pVolumeWarning != NULL)
    {
        g_signal_handlers_disconnect_by_data (self->pPrivate->pVolumeWarning, self);
    }

    if (self->pPrivate->pOptions != NULL)
    {
        g_signal_handlers_disconnect_by_data (self->pPrivate->pOptions, self);
    }

    g_clear_object (&self->pPrivate->pIndicator);
    g_clear_object (&self->pPrivate->pActions);
    g_clear_object (&self->pPrivate->pPlayers);
    g_clear_object (&self->pPrivate->pVolumeControl);
    g_clear_object (&self->pPrivate->pVolumeWarning);
    g_clear_object (&self->pPrivate->pOptions);
    g_clear_object (&self->pPrivate->pNotification);
    g_clear_object (&self->pPrivate->pMenu);
    g_clear_object (&self->pPrivate->pVolumeSection);
    g_clear_pointer (&self->pPrivate->pPlayerMenuHandlers, g_hash_table_unref);
    g_clear_pointer (&self->pPrivate->pPulseMainloop, pa_glib_mainloop_free);

    if (self->pPrivate->bNotifyInitialized)
    {
        notify_uninit ();
        self->pPrivate->bNotifyInitialized = FALSE;
    }

    G_OBJECT_CLASS (indicatorSound_parent_class)->dispose (pObject);
}

static void indicatorSound_class_init (IndicatorSoundClass *pClass)
{
    G_OBJECT_CLASS (pClass)->dispose = onDispose;
}

IndicatorSound* indicatorSound_new (void)
{
    IndicatorSound *self = g_object_new (INDICATOR_SOUND_TYPE, NULL);

    return self;
}
