#include <glib/gi18n.h>
#include <string.h>
#include "notification.h"
#include "bus-watch-namespace.h"

G_DEFINE_TYPE_WITH_PRIVATE (Notification, notification, G_TYPE_OBJECT)

enum
{
    NOTIFICATION_PROP_0,
    NOTIFICATION_PROP_KIND,
    NOTIFICATION_N_PROPERTIES
};

enum
{
    NOTIFICATION_SIGNAL_USER_RESPONDED,
    NOTIFICATION_N_SIGNALS
};

static GParamSpec *m_lNotificationProperties[NOTIFICATION_N_PROPERTIES];
static guint m_lNotificationSignals[NOTIFICATION_N_SIGNALS];
static GList *m_lServerCapabilities = NULL;
static gboolean m_bServerCapabilitiesLoaded = FALSE;

static void clearServerCapabilities (void)
{
    g_list_free_full (m_lServerCapabilities, g_free);
    m_lServerCapabilities = NULL;
    m_bServerCapabilitiesLoaded = FALSE;
}

static gint getId (NotifyNotification *pNotification)
{
    gint nId = 0;
    g_object_get (pNotification, "id", &nId, NULL);

    return nId;
}

static gboolean actionsSupported (void)
{
    if (!m_bServerCapabilitiesLoaded)
    {
        m_lServerCapabilities = notify_get_server_caps ();
        m_bServerCapabilitiesLoaded = TRUE;
    }

    for (GList *pItem = m_lServerCapabilities; pItem != NULL; pItem = pItem->next)
    {
        gint nCapabilityComp = g_strcmp0 (pItem->data, "actions");
        gboolean bMatches = nCapabilityComp == 0;

        if (bMatches)
        {
            return TRUE;
        }
    }

    return FALSE;
}

static void onNameAppeared (GDBusConnection *pConnection G_GNUC_UNUSED, const gchar *sName G_GNUC_UNUSED, const gchar *sOwner G_GNUC_UNUSED, gpointer pUserData)
{
    Notification *self = NOTIFICATION (pUserData);

    clearServerCapabilities ();
    self->pPrivate->bSupportsActions = actionsSupported ();
}

static void onNameVanished (GDBusConnection *pConnection G_GNUC_UNUSED, const gchar *sName G_GNUC_UNUSED, gpointer pUserData)
{
    Notification *self = NOTIFICATION (pUserData);

    clearServerCapabilities ();
    self->pPrivate->bSupportsActions = FALSE;
}

static void onWarnClosed (NotifyNotification *pNotify, gpointer pUserData)
{
    Notification *self = NOTIFICATION (pUserData);

    notify_notification_clear_actions (pNotify);

    if (!self->pPrivate->bResponseHandled)
    {
        self->pPrivate->bResponseHandled = TRUE;
        g_signal_emit (self, m_lNotificationSignals[NOTIFICATION_SIGNAL_USER_RESPONDED], 0, NOTIFICATION_RESPONSE_CANCEL);
    }
}

static void constructed (GObject *pObject)
{
    Notification *self = NOTIFICATION (pObject);

    G_OBJECT_CLASS (notification_parent_class)->constructed (pObject);

    self->pPrivate->nWatchId = busWatchNamespace (G_BUS_TYPE_SESSION, "org.freedesktop.Notifications", onNameAppeared, onNameVanished, self, NULL);

    if (self->pPrivate->eKind == NOTIFICATION_KIND_INFO)
    {
        self->pPrivate->pNotification = notify_notification_new (_("Volume"), "", NULL);
        notify_notification_set_app_icon (self->pPrivate->pNotification, "audio-volume-muted");
    }
    else
    {
        self->pPrivate->pNotification = notify_notification_new (_("Allow volume above safe level?"), _("High volume can damage your hearing."), NULL);
        notify_notification_set_app_icon (self->pPrivate->pNotification, "dialog-warning");
        self->pPrivate->nWarnClosedHandler = g_signal_connect (self->pPrivate->pNotification, "closed", G_CALLBACK (onWarnClosed), self);
    }
}

static void finalize (GObject *pObject)
{
    Notification *self = NOTIFICATION (pObject);

    if (self->pPrivate->nWatchId != 0)
    {
        busUnwatchNamespace (self->pPrivate->nWatchId);
        self->pPrivate->nWatchId = 0;
    }

    if (self->pPrivate->pNotification != NULL)
    {
        if (self->pPrivate->nWarnClosedHandler != 0)
        {
            g_signal_handler_disconnect (self->pPrivate->pNotification, self->pPrivate->nWarnClosedHandler);
            self->pPrivate->nWarnClosedHandler = 0;
        }

        notify_notification_clear_actions (self->pPrivate->pNotification);
        gint nId = getId (self->pPrivate->pNotification);

        if (nId != 0)
        {
            GError *pError = NULL;
            gboolean bClosed = notify_notification_close (self->pPrivate->pNotification, &pError);

            if (!bClosed)
            {
                g_warning ("Unable to close notification: %s", pError != NULL ? pError->message : "unknown error");
            }

            g_clear_error (&pError);
        }
    }

    g_clear_object (&self->pPrivate->pNotification);

    G_OBJECT_CLASS (notification_parent_class)->finalize (pObject);
}

static void setProperty (GObject *pObject, guint nPropertyId, const GValue *pValue, GParamSpec *pSpec)
{
    Notification *self = NOTIFICATION (pObject);

    if (nPropertyId == NOTIFICATION_PROP_KIND)
    {
        self->pPrivate->eKind = g_value_get_uint (pValue);
    }
    else
    {
        G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);
    }
}

static void notification_class_init (NotificationClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->constructed = constructed;
    pObjectClass->finalize = finalize;
    pObjectClass->set_property = setProperty;

    m_lNotificationProperties[NOTIFICATION_PROP_KIND] = g_param_spec_uint ("kind", "Kind", "Notification kind", NOTIFICATION_KIND_INFO, NOTIFICATION_KIND_WARNING, NOTIFICATION_KIND_INFO, G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties (pObjectClass, NOTIFICATION_N_PROPERTIES, m_lNotificationProperties);
    m_lNotificationSignals[NOTIFICATION_SIGNAL_USER_RESPONDED] = g_signal_new ("user-responded", G_TYPE_FROM_CLASS (pClass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT);
}

static void notification_init (Notification *self)
{
    self->pPrivate = notification_get_instance_private (self);
    self->pPrivate->bSupportsActions = actionsSupported ();
}

void notificationClose (Notification *self)
{
    g_return_if_fail (IS_NOTIFICATION (self));

    self->pPrivate->bResponseHandled = TRUE;

    if (self->pPrivate->pNotification == NULL)
    {
        return;
    }

    gint nId = getId (self->pPrivate->pNotification);

    if (nId == 0)
    {
        return;
    }

    GError *pError = NULL;
    gboolean bClosed = notify_notification_close (self->pPrivate->pNotification, &pError);

    if (!bClosed)
    {
        g_warning ("Unable to close notification: %s", pError != NULL ? pError->message : "unknown error");
    }

    g_clear_error (&pError);
}

static gboolean show (Notification *self)
{
    if (self->pPrivate->pNotification == NULL)
    {
        return FALSE;
    }

    GError *pError = NULL;
    gboolean bShown = notify_notification_show (self->pPrivate->pNotification, &pError);

    if (!bShown)
    {
        g_warning ("Unable to show notification: %s", pError != NULL ? pError->message : "unknown error");
    }

    g_clear_error (&pError);

    return bShown;
}

Notification* notification_new (NotificationKind eKind)
{
    Notification *pNotification = g_object_new (NOTIFICATION_TYPE, "kind", eKind, NULL);

    return pNotification;
}

const gchar* notificationIcon (gdouble fVolume, gboolean bHighVolume)
{
    gint nValue = CLAMP ((gint) ((fVolume * 100.0) + 0.5), 0, 100);

    if (bHighVolume)
    {
        return "audio-volume-high";
    }

    if (nValue == 0)
    {
        return "audio-volume-muted";
    }

    if (nValue <= 30)
    {
        return "audio-volume-low";
    }

    if (nValue <= 70)
    {
        return "audio-volume-medium";
    }

    return "audio-volume-high";
}

void notificationShowInfo (Notification *self, VolumeControlActiveOutput eOutput, gdouble fVolume, gboolean bHighVolume)
{
    g_return_if_fail (IS_NOTIFICATION (self));

    if (self->pPrivate->pNotification == NULL)
    {
        return;
    }

    const gchar *sOutputLabel = NULL;

    switch (eOutput)
    {
        case VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS:
        {
            sOutputLabel = _("Speakers");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HEADPHONES:
        {
            sOutputLabel = _("Headphones");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_HEADPHONES:
        {
            sOutputLabel = _("Bluetooth headphones");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_BLUETOOTH_SPEAKER:
        {
            sOutputLabel = _("Bluetooth speaker");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_USB_SPEAKER:
        {
            sOutputLabel = _("Usb speaker");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_USB_HEADPHONES:
        {
            sOutputLabel = _("Usb headphones");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_SPEAKER:
        {
            sOutputLabel = _("HDMI speaker");

            break;
        }
        case VOLUME_CONTROL_ACTIVE_OUTPUT_HDMI_HEADPHONES:
        {
            sOutputLabel = _("HDMI headphones");

            break;
        }
        default:
        {
            break;
        }
    }

    GString *pLabel = g_string_new (sOutputLabel);
    g_string_append_c (pLabel, '\n');

    gboolean bScreenReader = FALSE;
    GSettingsSchemaSource *pSource = g_settings_schema_source_get_default ();

    if (pSource != NULL)
    {
        const gchar *sUserName = g_get_user_name ();
        gint nUserNameComp = g_strcmp0 (sUserName, "lightdm");
        const gchar *sSchemaId = nUserNameComp == 0 ? "org.ArcticaProject.arctica-greeter" : "org.gnome.desktop.a11y.applications";
        const gchar *sSchemaKey = nUserNameComp == 0 ? "screen-reader" : "screen-reader-enabled";
        GSettingsSchema *pSchema = g_settings_schema_source_lookup (pSource, sSchemaId, FALSE);

        if (pSchema != NULL)
        {
            gboolean bHasSchemaKey = g_settings_schema_has_key (pSchema, sSchemaKey);

            if (bHasSchemaKey)
            {
                GSettings *pSettings = g_settings_new_full (pSchema, NULL, NULL);
                bScreenReader = g_settings_get_boolean (pSettings, sSchemaKey);
                g_clear_object (&pSettings);
            }

            g_clear_pointer (&pSchema, g_settings_schema_unref);
        }
    }

    gint nValue = CLAMP ((gint) ((fVolume * 100.0) + 0.5), 0, 100);

    if (bScreenReader)
    {
        g_string_append_printf (pLabel, "%d%%", nValue);
    }
    else
    {
        guint nChars = CLAMP ((guint) ((fVolume * 20.0) + 0.5), 0, 20);

        for (guint nChar = 0; nChar < nChars; nChar++)
        {
            g_string_append (pLabel, "◼");
        }
    }

    notify_notification_update (self->pPrivate->pNotification, _("Volume"), pLabel->str, NULL);
    g_string_free (pLabel, TRUE);
    const gchar *sIcon = notificationIcon (fVolume, bHighVolume);
    notify_notification_set_app_icon (self->pPrivate->pNotification, sIcon);
    show (self);
}

static void notificationAction (NotifyNotification *pNotify G_GNUC_UNUSED, gchar *sAction, gpointer pUserData)
{
    Notification *self = NOTIFICATION (pUserData);

    if (self->pPrivate->bResponseHandled)
    {
        return;
    }

    NotificationResponse eResponse = NOTIFICATION_RESPONSE_CANCEL;
    self->pPrivate->bResponseHandled = TRUE;
    gint nActionComp = g_strcmp0 (sAction, "ok");

    if (nActionComp == 0)
    {
        eResponse = NOTIFICATION_RESPONSE_OK;
    }

    g_signal_emit (self, m_lNotificationSignals[NOTIFICATION_SIGNAL_USER_RESPONDED], 0, eResponse);
}

gboolean notificationShowWarning (Notification *self)
{
    g_return_val_if_fail (IS_NOTIFICATION (self), FALSE);

    if (!self->pPrivate->bSupportsActions)
    {
        self->pPrivate->bResponseHandled = TRUE;

        return FALSE;
    }

    if (self->pPrivate->pNotification == NULL)
    {
        self->pPrivate->bResponseHandled = TRUE;

        return FALSE;
    }

    self->pPrivate->bResponseHandled = FALSE;
    notify_notification_clear_actions (self->pPrivate->pNotification);
    notify_notification_add_action (self->pPrivate->pNotification, "ok", _("OK"), notificationAction, self, NULL);
    notify_notification_add_action (self->pPrivate->pNotification, "cancel", _("Cancel"), notificationAction, self, NULL);
    gboolean bShown = show (self);

    if (!bShown)
    {
        self->pPrivate->bResponseHandled = TRUE;
    }

    return bShown;
}
