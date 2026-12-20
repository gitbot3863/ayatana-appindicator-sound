#include "accounts-service-access.h"

G_DEFINE_TYPE_WITH_PRIVATE (AccountsServiceAccess, accountsServiceAccess, G_TYPE_OBJECT)

typedef struct
{
    AccountsServiceAccess *self;
    gchar *sUsername;
    guint nGeneration;
} AccountsServiceAccessRequest;

enum
{
    ACCOUNTS_PROP_0,
    ACCOUNTS_PROP_VOLUME,
    ACCOUNTS_PROP_MUTE,
    ACCOUNTS_N_PROPERTIES
};

static GParamSpec *m_lProperties[ACCOUNTS_N_PROPERTIES];

static AccountsServiceAccessRequest* requestNew (AccountsServiceAccess *self, const gchar *sUsername)
{
    AccountsServiceAccessRequest *pRequest = g_new0 (AccountsServiceAccessRequest, 1);
    pRequest->self = g_object_ref (self);
    pRequest->sUsername = g_strdup (sUsername);
    pRequest->nGeneration = self->pPrivate->nGeneration;

    return pRequest;
}

static void requestFree (AccountsServiceAccessRequest *pRequest)
{
    g_clear_object (&pRequest->self);
    g_clear_pointer (&pRequest->sUsername, g_free);
    g_free (pRequest);
}

static gboolean requestIsCurrent (AccountsServiceAccessRequest *pRequest)
{
    return pRequest->nGeneration == pRequest->self->pPrivate->nGeneration;
}

static void onGetProperty (GObject *pObject, guint nPropertyId, GValue *pValue, GParamSpec *pSpec)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pObject);

    switch (nPropertyId)
    {
        case ACCOUNTS_PROP_VOLUME:
        {
            g_value_set_double (pValue, self->pPrivate->fVolume);

            break;
        }
        case ACCOUNTS_PROP_MUTE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bMute);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (pObject, nPropertyId, pSpec);

            break;
        }
    }
}

static void onSetProperty (GObject *pObject, guint nPropertyId, const GValue *pValue, GParamSpec *pSpec)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pObject);

    switch (nPropertyId)
    {
        case ACCOUNTS_PROP_VOLUME:
        {
            gdouble fVolume = g_value_get_double (pValue);
            accountsServiceAccessSetVolume (self, fVolume);

            break;
        }
        case ACCOUNTS_PROP_MUTE:
        {
            gboolean bMute = g_value_get_boolean (pValue);
            accountsServiceAccessSetMute (self, bMute);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (pObject, nPropertyId, pSpec);

            break;
        }
    }
}

static void onFinalize (GObject *pObject)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pObject);
    g_cancellable_cancel (self->pPrivate->pCancellable);
    g_clear_object (&self->pPrivate->pCancellable);
    g_clear_object (&self->pPrivate->pUserProxy);
    g_clear_object (&self->pPrivate->pGreeterProxy);

    G_OBJECT_CLASS (accountsServiceAccess_parent_class)->finalize (pObject);
}

static void accountsServiceAccess_class_init (AccountsServiceAccessClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    pObjectClass->get_property = onGetProperty;
    pObjectClass->set_property = onSetProperty;
    pObjectClass->finalize = onFinalize;
    m_lProperties[ACCOUNTS_PROP_VOLUME] = g_param_spec_double ("volume", "Volume", "Output volume synchronised with AccountsService", 0.0, 1.0, 0.0, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    m_lProperties[ACCOUNTS_PROP_MUTE] = g_param_spec_boolean ("mute", "Mute", "Mute state synchronised with AccountsService", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties (pObjectClass, ACCOUNTS_N_PROPERTIES, m_lProperties);
}

static void accountsServiceAccess_init (AccountsServiceAccess *self)
{
    self->pPrivate = accountsServiceAccess_get_instance_private (self);
    self->pPrivate->pCancellable = g_cancellable_new ();
}

static void onPropertiesChanged (GDBusProxy *pProxy G_GNUC_UNUSED, GVariant *pChangedProperties, const gchar * const *lInvalidated G_GNUC_UNUSED, gpointer pUserData)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pUserData);
    GVariant *pValue = g_variant_lookup_value (pChangedProperties, "Volume", G_VARIANT_TYPE_DOUBLE);

    if (pValue != NULL)
    {
        gdouble fVolume = g_variant_get_double (pValue);

        if (fVolume >= 0.0)
        {
            gboolean bVolumeWasAmplified = fVolume > 1.0;
            fVolume = MIN (fVolume, 1.0);

            if (self->pPrivate->fVolume != fVolume)
            {
                self->pPrivate->fVolume = fVolume;
                g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[ACCOUNTS_PROP_VOLUME]);
            }

            if (bVolumeWasAmplified)
            {
                accountsServiceAccessSetVolume (self, fVolume);
            }
        }

        g_variant_unref (pValue);
    }

    pValue = g_variant_lookup_value (pChangedProperties, "Muted", G_VARIANT_TYPE_BOOLEAN);

    if (pValue != NULL)
    {
        gboolean bMute = g_variant_get_boolean (pValue);

        if (self->pPrivate->bMute != bMute)
        {
            self->pPrivate->bMute = bMute;
            g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[ACCOUNTS_PROP_MUTE]);
        }

        g_variant_unref (pValue);
    }
}

static void onConnectionCallComplete (GObject *pObject, GAsyncResult *pResult, gpointer pUserData G_GNUC_UNUSED)
{
    GError *pError = NULL;
    GVariant *pResultValue = g_dbus_connection_call_finish (G_DBUS_CONNECTION (pObject), pResult, &pError);

    if (pResultValue == NULL)
    {
        gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

        if (!bCancelled)
        {
            g_warning ("Unable to synchronise property with AccountsService: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);

        return;
    }

    g_variant_unref (pResultValue);
}

void accountsServiceAccessSetMute (AccountsServiceAccess *self, gboolean bMute)
{
    g_return_if_fail (IS_ACCOUNTS_SERVICE_ACCESS (self));

    if (self->pPrivate->pUserProxy == NULL)
    {
        return;
    }

    GDBusConnection *pConnection = g_dbus_proxy_get_connection (self->pPrivate->pUserProxy);
    const gchar *sName = g_dbus_proxy_get_name (self->pPrivate->pUserProxy);
    const gchar *sPath = g_dbus_proxy_get_object_path (self->pPrivate->pUserProxy);
    GVariant *pMute = g_variant_new_boolean (bMute);
    GVariant *pParameters = g_variant_new ("(ssv)", "org.ayatana.appindicator.sound.AccountsService", "Muted", pMute);
    g_dbus_connection_call (pConnection, sName, sPath, "org.freedesktop.DBus.Properties", "Set", pParameters, NULL, G_DBUS_CALL_FLAGS_NONE, -1, self->pPrivate->pCancellable, onConnectionCallComplete, NULL);
}

void accountsServiceAccessSetVolume (AccountsServiceAccess *self, gdouble fVolume)
{
    g_return_if_fail (IS_ACCOUNTS_SERVICE_ACCESS (self));
    fVolume = CLAMP (fVolume, 0.0, 1.0);

    if (self->pPrivate->pUserProxy == NULL)
    {
        return;
    }

    GDBusConnection *pConnection = g_dbus_proxy_get_connection (self->pPrivate->pUserProxy);
    const gchar *sName = g_dbus_proxy_get_name (self->pPrivate->pUserProxy);
    const gchar *sPath = g_dbus_proxy_get_object_path (self->pPrivate->pUserProxy);
    GVariant *pVolume = g_variant_new_double (fVolume);
    GVariant *pParameters = g_variant_new ("(ssv)", "org.ayatana.appindicator.sound.AccountsService", "Volume", pVolume);
    g_dbus_connection_call (pConnection, sName, sPath, "org.freedesktop.DBus.Properties", "Set", pParameters, NULL, G_DBUS_CALL_FLAGS_NONE, -1, self->pPrivate->pCancellable, onConnectionCallComplete, NULL);
}

static void onGetAllComplete (GObject *pObject, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccessRequest *pRequest = pUserData;
    GError *pError = NULL;
    GVariant *pResultValue = g_dbus_connection_call_finish (G_DBUS_CONNECTION (pObject), pResult, &pError);

    if (pResultValue == NULL)
    {
        gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

        if (!bCancelled)
        {
            g_debug ("Unable to get AccountsService properties: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        requestFree (pRequest);

        return;
    }

    gboolean bIsCurrent = requestIsCurrent (pRequest);

    if (bIsCurrent)
    {
        GVariant *pProperties = NULL;
        g_variant_get (pResultValue, "(@a{sv})", &pProperties);
        onPropertiesChanged (NULL, pProperties, NULL, pRequest->self);
        g_variant_unref (pProperties);
    }

    g_variant_unref (pResultValue);
    requestFree (pRequest);
}

static void onUserProxyReady (GObject *pObject G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccessRequest *pRequest = pUserData;
    GError *pError = NULL;
    GDBusProxy *pProxy = g_dbus_proxy_new_for_bus_finish (pResult, &pError);
    gboolean bIsCurrent = FALSE;
    gboolean bCancelled = FALSE;

    if (pProxy != NULL)
    {
        bIsCurrent = requestIsCurrent (pRequest);
    }

    if (pProxy == NULL)
    {
        bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    }

    if (pProxy == NULL || !bIsCurrent)
    {
        if (pProxy == NULL && !bCancelled)
        {
            g_warning ("Unable to create AccountsService user proxy: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        g_clear_object (&pProxy);
        requestFree (pRequest);

        return;
    }

    g_set_object (&pRequest->self->pPrivate->pUserProxy, pProxy);
    g_signal_connect_object (pRequest->self->pPrivate->pUserProxy, "g-properties-changed", G_CALLBACK (onPropertiesChanged), pRequest->self, 0);
    GDBusConnection *pConnection = g_dbus_proxy_get_connection (pRequest->self->pPrivate->pUserProxy);
    const gchar *sName = g_dbus_proxy_get_name (pRequest->self->pPrivate->pUserProxy);
    const gchar *sPath = g_dbus_proxy_get_object_path (pRequest->self->pPrivate->pUserProxy);
    GVariant *pService = g_variant_new ("(s)", "org.ayatana.appindicator.sound.AccountsService");
    g_dbus_connection_call (pConnection, sName, sPath, "org.freedesktop.DBus.Properties", "GetAll", pService, G_VARIANT_TYPE ("(a{sv})"), G_DBUS_CALL_FLAGS_NONE, -1, pRequest->self->pPrivate->pCancellable, onGetAllComplete, pRequest);
    g_object_unref (pProxy);
}

static void onFindUserComplete (GObject *pObject, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccessRequest *pRequest = pUserData;
    GError *pError = NULL;
    GVariant *pResultValue = g_dbus_proxy_call_finish (G_DBUS_PROXY (pObject), pResult, &pError);
    gboolean bIsCurrent = FALSE;
    gboolean bCancelled = FALSE;

    if (pResultValue != NULL)
    {
        bIsCurrent = requestIsCurrent (pRequest);
    }

    if (pResultValue == NULL)
    {
        bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    }

    if (pResultValue == NULL || !bIsCurrent)
    {
        if (pResultValue == NULL && !bCancelled)
        {
            g_warning ("Unable to find AccountsService user: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        g_clear_pointer (&pResultValue, g_variant_unref);
        requestFree (pRequest);

        return;
    }

    const gchar *sPath = NULL;
    g_variant_get (pResultValue, "(&o)", &sPath);
    g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES, NULL, "org.freedesktop.Accounts", sPath, "org.ayatana.appindicator.sound.AccountsService", pRequest->self->pPrivate->pCancellable, onUserProxyReady, pRequest);
    g_variant_unref (pResultValue);
}

static void onAccountsProxyReady (GObject *pObject G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccessRequest *pRequest = pUserData;
    GError *pError = NULL;
    GDBusProxy *pProxy = g_dbus_proxy_new_for_bus_finish (pResult, &pError);
    gboolean bIsCurrent = FALSE;
    gboolean bCancelled = FALSE;

    if (pProxy != NULL)
    {
        bIsCurrent = requestIsCurrent (pRequest);
    }

    if (pProxy == NULL)
    {
        bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    }

    if (pProxy == NULL || !bIsCurrent)
    {
        if (pProxy == NULL && !bCancelled)
        {
            g_warning ("Unable to create AccountsService proxy: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        g_clear_object (&pProxy);
        requestFree (pRequest);

        return;
    }

    GVariant *pUser = g_variant_new ("(s)", pRequest->sUsername);
    g_dbus_proxy_call (pProxy, "FindUserByName", pUser, G_DBUS_CALL_FLAGS_NONE, -1, pRequest->self->pPrivate->pCancellable, onFindUserComplete, pRequest);
    g_object_unref (pProxy);
}

static void setupUser (AccountsServiceAccess *self, const gchar *sUsername)
{
    self->pPrivate->nGeneration++;
    g_clear_object (&self->pPrivate->pUserProxy);

    if (sUsername == NULL || *sUsername == '\0' || sUsername[0] == '*')
    {
        return;
    }

    AccountsServiceAccessRequest *pRequest = requestNew (self, sUsername);
    g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES | G_DBUS_PROXY_FLAGS_DO_NOT_CONNECT_SIGNALS, NULL, "org.freedesktop.Accounts", "/org/freedesktop/Accounts", "org.freedesktop.Accounts", self->pPrivate->pCancellable, onAccountsProxyReady, pRequest);
}

static void onGreeterGetUserComplete (GObject *pObject, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccessRequest *pRequest = pUserData;
    GError *pError = NULL;
    GVariant *pResultValue = g_dbus_proxy_call_finish (G_DBUS_PROXY (pObject), pResult, &pError);
    gboolean bIsCurrent = FALSE;
    gboolean bCancelled = FALSE;

    if (pResultValue != NULL)
    {
        bIsCurrent = requestIsCurrent (pRequest);
    }

    if (pResultValue == NULL)
    {
        bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    }

    if (pResultValue == NULL || !bIsCurrent)
    {
        if (pResultValue == NULL && !bCancelled)
        {
            g_warning ("Unable to get selected greeter user: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        g_clear_pointer (&pResultValue, g_variant_unref);
        requestFree (pRequest);

        return;
    }

    const gchar *sUsername = NULL;
    g_variant_get (pResultValue, "(&s)", &sUsername);
    setupUser (pRequest->self, sUsername);
    g_variant_unref (pResultValue);
    requestFree (pRequest);
}

static void onGreeterSignal (GDBusProxy *pProxy G_GNUC_UNUSED, const gchar *sSenderName G_GNUC_UNUSED, const gchar *sSignalName, GVariant *pParameters, gpointer pUserData)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pUserData);
    gint nSignalNameComp = g_strcmp0 (sSignalName, "UserChanged");
    gboolean bUserChanged = nSignalNameComp == 0;

    if (bUserChanged)
    {
        const gchar *sUsername = NULL;
        g_variant_get (pParameters, "(&s)", &sUsername);
        setupUser (self, sUsername);
    }
}

static void onGreeterProxyReady (GObject *pObject G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    AccountsServiceAccess *self = ACCOUNTS_SERVICE_ACCESS (pUserData);
    GError *pError = NULL;
    GDBusProxy *pProxy = g_dbus_proxy_new_for_bus_finish (pResult, &pError);

    if (pProxy == NULL)
    {
        gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

        if (!bCancelled)
        {
            g_warning ("Unable to get greeter proxy: %s", pError != NULL ? pError->message : "unknown error");
        }

        g_clear_error (&pError);
        g_object_unref (self);

        return;
    }

    g_set_object (&self->pPrivate->pGreeterProxy, pProxy);
    g_signal_connect_object (self->pPrivate->pGreeterProxy, "g-signal", G_CALLBACK (onGreeterSignal), self, 0);
    AccountsServiceAccessRequest *pRequest = requestNew (self, NULL);
    g_dbus_proxy_call (self->pPrivate->pGreeterProxy, "GetUser", NULL, G_DBUS_CALL_FLAGS_NONE, -1, self->pPrivate->pCancellable, onGreeterGetUserComplete, pRequest);
    g_object_unref (pProxy);
    g_object_unref (self);
}

AccountsServiceAccess* accountsServiceAccess_new (void)
{
    AccountsServiceAccess *self = g_object_new (ACCOUNTS_SERVICE_ACCESS_TYPE, NULL);
    const gchar *sSessionClass = g_getenv ("XDG_SESSION_CLASS");
    const gchar *sUsername = g_getenv ("USER");
    gint nGreeterComp = g_strcmp0 (sSessionClass, "greeter");

    if (nGreeterComp == 0)
    {
        AccountsServiceAccess *pAccessRef = g_object_ref (self);
        g_dbus_proxy_new_for_bus (G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES, NULL, "org.ayatana.greeter", "/org/ayatana/greeter", "org.ayatana.greeter", self->pPrivate->pCancellable, onGreeterProxyReady, pAccessRef);
    }
    else if (sUsername != NULL && *sUsername != '\0')
    {
        setupUser (self, sUsername);
    }

    return self;
}

gboolean accountsServiceAccessGetMute (AccountsServiceAccess *self)
{
    g_return_val_if_fail (IS_ACCOUNTS_SERVICE_ACCESS (self), FALSE);

    return self->pPrivate->bMute;
}

gdouble accountsServiceAccessGetVolume (AccountsServiceAccess *self)
{
    g_return_val_if_fail (IS_ACCOUNTS_SERVICE_ACCESS (self), 0.0);

    return self->pPrivate->fVolume;
}
