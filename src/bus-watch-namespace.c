#include "bus-watch-namespace.h"

typedef struct
{
    guint nId;
    gchar *sNameSpace;
    GBusNameAppearedCallback pAppearedHandler;
    GBusNameVanishedCallback pVanishedHandler;
    gpointer pUserData;
    GDestroyNotify pUserDataDestroy;
    GDBusConnection *pConnection;
    gulong nConnectionHandler;
    GCancellable *pCancellable;
    GHashTable *dNames;
    guint nSubscriptionId;
} NamespaceWatcher;

typedef struct
{
    NamespaceWatcher *pWatcher;
    gchar *sName;
} GetNameOwnerData;

static guint m_nNamespaceWatcherNextId;
static GHashTable *m_dNamespaceWatcherWatchers;

static void stop (gpointer pData)
{
    NamespaceWatcher *pWatcher = pData;

    g_cancellable_cancel (pWatcher->pCancellable);
    g_object_unref (pWatcher->pCancellable);

    if (pWatcher->nSubscriptionId != 0)
    {
        g_dbus_connection_signal_unsubscribe (pWatcher->pConnection, pWatcher->nSubscriptionId);
    }

    if (pWatcher->pVanishedHandler != NULL)
    {
        GHashTableIter cIter;
        g_hash_table_iter_init (&cIter, pWatcher->dNames);
        const gchar *sName = NULL;
        gboolean bHasName = g_hash_table_iter_next (&cIter, (gpointer *) &sName, NULL);

        while (bHasName)
        {
            pWatcher->pVanishedHandler (pWatcher->pConnection, sName, pWatcher->pUserData);
            bHasName = g_hash_table_iter_next (&cIter, (gpointer*) &sName, NULL);
        }
    }

    if (pWatcher->pUserDataDestroy != NULL)
    {
        pWatcher->pUserDataDestroy (pWatcher->pUserData);
    }

    if (pWatcher->pConnection != NULL)
    {
        g_signal_handler_disconnect (pWatcher->pConnection, pWatcher->nConnectionHandler);
        g_object_unref (pWatcher->pConnection);
    }

    g_hash_table_unref (pWatcher->dNames);
    g_hash_table_remove (m_dNamespaceWatcherWatchers, GUINT_TO_POINTER (pWatcher->nId));
    guint nWatchers = g_hash_table_size (m_dNamespaceWatcherWatchers);

    if (nWatchers == 0)
    {
        g_clear_pointer (&m_dNamespaceWatcherWatchers, g_hash_table_destroy);
    }

    g_free (pWatcher->sNameSpace);
    g_free (pWatcher);
}

static void nameAppeared (NamespaceWatcher *pWatcher, const gchar *sName, const gchar *sOwner)
{
    gboolean bAlreadyKnown = g_hash_table_contains (pWatcher->dNames, sName);

    if (bAlreadyKnown)
    {
        return;
    }

    gchar *sNameCopy = g_strdup (sName);
    g_hash_table_add (pWatcher->dNames, sNameCopy);

    if (pWatcher->pAppearedHandler != NULL)
    {
        pWatcher->pAppearedHandler (pWatcher->pConnection, sName, sOwner, pWatcher->pUserData);
    }
}

static void nameVanished (NamespaceWatcher *pWatcher, const gchar *sName)
{
    gboolean bRemoved = g_hash_table_remove (pWatcher->dNames, sName);

    if (bRemoved && pWatcher->pVanishedHandler != NULL)
    {
        pWatcher->pVanishedHandler (pWatcher->pConnection, sName, pWatcher->pUserData);
    }
}

static void onNameOwnerChanged (GDBusConnection *pConnection G_GNUC_UNUSED, const gchar *sSenderName G_GNUC_UNUSED, const gchar *sObjectPath G_GNUC_UNUSED, const gchar *sInterfaceName G_GNUC_UNUSED, const gchar *sSignalName G_GNUC_UNUSED, GVariant *pParameters, gpointer pUserData)
{
    NamespaceWatcher *pWatcher = pUserData;
    const gchar *sName = NULL;
    const gchar *sOldOwner = NULL;
    const gchar *sNewOwner = NULL;
    g_variant_get (pParameters, "(&s&s&s)", &sName, &sOldOwner, &sNewOwner);

    if (sOldOwner[0] != '\0')
    {
        nameVanished (pWatcher, sName);
    }

    if (sNewOwner[0] != '\0')
    {
        nameAppeared (pWatcher, sName, sNewOwner);
    }
}

static void onGotNameOwner (GObject *pObject, GAsyncResult *pResult, gpointer pUserData)
{
    GetNameOwnerData *pData = pUserData;
    GError *pError = NULL;
    GVariant *pReply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (pObject), pResult, &pError);
    gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

    if (bCancelled)
    {
        g_clear_error (&pError);

        goto OUT;
    }

    if (pReply == NULL)
    {
        gboolean bNameHasNoOwner = g_error_matches (pError, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER);

        if (pError != NULL && !bNameHasNoOwner)
        {
            g_warning ("busWatchNamespace: error calling org.freedesktop.DBus.GetNameOwner: %s", pError->message);
        }

        g_clear_error (&pError);

        goto OUT;
    }

    const gchar *sOwner = NULL;
    g_variant_get (pReply, "(&s)", &sOwner);
    nameAppeared (pData->pWatcher, pData->sName, sOwner);
    g_variant_unref (pReply);

OUT:
    g_free (pData->sName);
    g_slice_free (GetNameOwnerData, pData);
}

static void onNamesListed (GObject *pObject, GAsyncResult *pResult, gpointer pUserData)
{
    NamespaceWatcher *pWatcher = pUserData;
    GError *pError = NULL;
    GVariant *pReply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (pObject), pResult, &pError);
    gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

    if (bCancelled)
    {
        g_clear_error (&pError);

        return;
    }

    if (pReply == NULL)
    {
        g_warning ("busWatchNamespace: error calling org.freedesktop.DBus.ListNames: %s", pError != NULL ? pError->message : "unknown error");
        g_clear_error (&pError);

        return;
    }

    gsize nNameSpaceLength = strlen (pWatcher->sNameSpace);
    GVariantIter *pIter = NULL;
    g_variant_get (pReply, "(as)", &pIter);
    const gchar *sName = NULL;
    gboolean bHasName = g_variant_iter_next (pIter, "&s", &sName);

    while (bHasName)
    {
        gboolean bMatchesNamespace = g_str_has_prefix (sName, pWatcher->sNameSpace);

        if (bMatchesNamespace && (sName[nNameSpaceLength] == '\0' || sName[nNameSpaceLength] == '.'))
        {
            GetNameOwnerData *pData = g_slice_new (GetNameOwnerData);
            pData->pWatcher = pWatcher;
            pData->sName = g_strdup (sName);
            GVariant *pArguments = g_variant_new ("(s)", sName);
            g_dbus_connection_call (pWatcher->pConnection, "org.freedesktop.DBus", "/", "org.freedesktop.DBus", "GetNameOwner", pArguments, G_VARIANT_TYPE ("(s)"), G_DBUS_CALL_FLAGS_NONE, -1, pWatcher->pCancellable, onGotNameOwner, pData);
        }

        bHasName = g_variant_iter_next (pIter, "&s", &sName);
    }

    g_variant_iter_free (pIter);
    g_variant_unref (pReply);
}

static void onConnectionClosed (GDBusConnection *pConnection G_GNUC_UNUSED, gboolean bRemotePeerVanished G_GNUC_UNUSED, GError *pError G_GNUC_UNUSED, gpointer pUserData)
{
    NamespaceWatcher *pWatcher = pUserData;
    stop (pWatcher);
}

static void onGotBus (GObject *pObject G_GNUC_UNUSED, GAsyncResult *pResult, gpointer pUserData)
{
    NamespaceWatcher *pWatcher = pUserData;
    GError *pError = NULL;
    GDBusConnection *pConnection = g_bus_get_finish (pResult, &pError);
    gboolean bCancelled = g_error_matches (pError, G_IO_ERROR, G_IO_ERROR_CANCELLED);

    if (bCancelled)
    {
        g_clear_error (&pError);

        return;
    }

    if (pConnection == NULL)
    {
        stop (pWatcher);

        return;
    }

    pWatcher->pConnection = pConnection;
    pWatcher->nConnectionHandler = g_signal_connect (pWatcher->pConnection, "closed", G_CALLBACK (onConnectionClosed), pWatcher);
    pWatcher->nSubscriptionId = g_dbus_connection_signal_subscribe (pWatcher->pConnection, "org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", "/org/freedesktop/DBus", pWatcher->sNameSpace, G_DBUS_SIGNAL_FLAGS_MATCH_ARG0_NAMESPACE, onNameOwnerChanged, pWatcher, NULL);
    g_dbus_connection_call (pWatcher->pConnection, "org.freedesktop.DBus", "/", "org.freedesktop.DBus", "ListNames", NULL, G_VARIANT_TYPE ("(as)"), G_DBUS_CALL_FLAGS_NONE, -1, pWatcher->pCancellable, onNamesListed, pWatcher);
}

guint busWatchNamespace (GBusType eBusType, const gchar *sNameSpace, GBusNameAppearedCallback pAppearedHandler, GBusNameVanishedCallback pVanishedHandler, gpointer pUserData, GDestroyNotify pUserDataDestroy)
{
    NamespaceWatcher *pWatcher = NULL;
    gboolean bInterface = g_dbus_is_interface_name (sNameSpace);
    gboolean bValidNameSpace = (sNameSpace != NULL && bInterface);

    g_return_val_if_fail (bValidNameSpace, 0);
    g_return_val_if_fail (pAppearedHandler != NULL || pVanishedHandler != NULL, 0);

    if (m_dNamespaceWatcherWatchers == NULL)
    {
        m_dNamespaceWatcherWatchers = g_hash_table_new (g_direct_hash, g_direct_equal);
    }

    pWatcher = g_new0 (NamespaceWatcher, 1);

    while (TRUE)
    {
        pWatcher->nId = ++m_nNamespaceWatcherNextId;
        gboolean bContains = g_hash_table_contains (m_dNamespaceWatcherWatchers, GUINT_TO_POINTER (pWatcher->nId));

        if (pWatcher->nId != 0 && !bContains)
        {
            break;
        }
    }

    pWatcher->sNameSpace = g_strdup (sNameSpace);
    pWatcher->pAppearedHandler = pAppearedHandler;
    pWatcher->pVanishedHandler = pVanishedHandler;
    pWatcher->pUserData = pUserData;
    pWatcher->pUserDataDestroy = pUserDataDestroy;
    pWatcher->pCancellable = g_cancellable_new ();
    pWatcher->dNames = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);

    g_hash_table_insert (m_dNamespaceWatcherWatchers, GUINT_TO_POINTER (pWatcher->nId), pWatcher);
    g_bus_get (eBusType, pWatcher->pCancellable, onGotBus, pWatcher);

    return pWatcher->nId;
}

void busUnwatchNamespace (guint nId)
{
    if (m_dNamespaceWatcherWatchers != NULL)
    {
        NamespaceWatcher *pWatcher = g_hash_table_lookup (m_dNamespaceWatcherWatchers, GUINT_TO_POINTER (nId));

        if (pWatcher != NULL)
        {
            g_hash_table_remove_all (pWatcher->dNames);
            stop (pWatcher);
        }
    }
}
