#include "test-dbus.h"
#include "notifications-mock.h"

static const gchar *m_sIntrospectionXml =
    "<node>"
    "   <interface name='org.freedesktop.Notifications'>"
    "       <method name='GetCapabilities'>"
    "           <arg name='capabilities' type='as' direction='out'/>"
    "       </method>"
    "       <method name='GetServerInformation'>"
    "           <arg name='name' type='s' direction='out'/>"
    "           <arg name='vendor' type='s' direction='out'/>"
    "           <arg name='version' type='s' direction='out'/>"
    "           <arg name='spec_version' type='s' direction='out'/>"
    "       </method>"
    "       <method name='Notify'>"
    "           <arg name='app_name' type='s' direction='in'/>"
    "           <arg name='replaces_id' type='u' direction='in'/>"
    "           <arg name='app_icon' type='s' direction='in'/>"
    "           <arg name='summary' type='s' direction='in'/>"
    "           <arg name='body' type='s' direction='in'/>"
    "           <arg name='actions' type='as' direction='in'/>"
    "           <arg name='hints' type='a{sv}' direction='in'/>"
    "           <arg name='expire_timeout' type='i' direction='in'/>"
    "           <arg name='id' type='u' direction='out'/>"
    "       </method>"
    "       <method name='CloseNotification'>"
    "           <arg name='id' type='u' direction='in'/>"
    "       </method>"
    "       <signal name='ActionInvoked'>"
    "           <arg name='id' type='u'/>"
    "           <arg name='action_key' type='s'/>"
    "       </signal>"
    "       <signal name='NotificationClosed'>"
    "           <arg name='id' type='u'/>"
    "           <arg name='reason' type='u'/>"
    "       </signal>"
    "   </interface>"
    "</node>";

static GDBusInterfaceVTable m_cInterfaceVTable;

static void notificationMockEntryFree (gpointer pEntry)
{
    NotificationMockEntry *pNotification = pEntry;

    if (pNotification == NULL)
    {
        return;
    }

    g_clear_pointer (&pNotification->sAppName, g_free);
    g_clear_pointer (&pNotification->sAppIcon, g_free);
    g_clear_pointer (&pNotification->sSummary, g_free);
    g_clear_pointer (&pNotification->sBody, g_free);
    g_clear_pointer (&pNotification->pActions, g_ptr_array_unref);
    g_free (pNotification);
}

static NotificationMockEntry* notificationMockEntryCopy (const NotificationMockEntry *pSource)
{
    NotificationMockEntry *pCopy = g_new0 (NotificationMockEntry, 1);
    pCopy->sAppName = g_strdup (pSource->sAppName);
    pCopy->nReplaceId = pSource->nReplaceId;
    pCopy->sAppIcon = g_strdup (pSource->sAppIcon);
    pCopy->sSummary = g_strdup (pSource->sSummary);
    pCopy->sBody = g_strdup (pSource->sBody);
    pCopy->nId = pSource->nId;
    pCopy->nTimeout = pSource->nTimeout;
    pCopy->bClosed = pSource->bClosed;
    pCopy->pActions = g_ptr_array_new_with_free_func (g_free);

    for (guint nIndex = 0; nIndex < pSource->pActions->len; nIndex++)
    {
        const gchar *sAction = g_ptr_array_index (pSource->pActions, nIndex);
        gchar *sActionCopy = g_strdup (sAction);
        g_ptr_array_add (pCopy->pActions, sActionCopy);
    }

    return pCopy;
}

static void notificationsMockMarkClosed (NotificationsMock *pMock, guint nId)
{
    g_mutex_lock (&pMock->cMutex);

    for (guint nIndex = 0; nIndex < pMock->pNotifications->len; nIndex++)
    {
        NotificationMockEntry *pNotification = g_ptr_array_index (pMock->pNotifications, nIndex);

        if (pNotification->nId == nId)
        {
            pNotification->bClosed = TRUE;
        }
    }

    g_mutex_unlock (&pMock->cMutex);
}

static NotificationMockEntry* notificationMockEntryNewFromParameters (GVariant *pParameters)
{
    NotificationMockEntry *pNotification = g_new0 (NotificationMockEntry, 1);
    GVariant *pValue = NULL;

    pNotification->pActions = g_ptr_array_new_with_free_func (g_free);

    pValue = g_variant_get_child_value (pParameters, 0);
    pNotification->sAppName = g_variant_dup_string (pValue, NULL);
    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 1);
    pNotification->nReplaceId = g_variant_get_uint32 (pValue);
    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 2);
    pNotification->sAppIcon = g_variant_dup_string (pValue, NULL);
    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 3);
    pNotification->sSummary = g_variant_dup_string (pValue, NULL);
    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 4);
    pNotification->sBody = g_variant_dup_string (pValue, NULL);
    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 5);
    GVariantIter cActions = {0};
    g_variant_iter_init (&cActions, pValue);
    const gchar *sAction = NULL;
    gboolean bHasAction = g_variant_iter_next (&cActions, "&s", &sAction);

    while (bHasAction)
    {
        gchar *sActionCopy = g_strdup (sAction);
        g_ptr_array_add (pNotification->pActions, sActionCopy);
        bHasAction = g_variant_iter_next (&cActions, "&s", &sAction);
    }

    g_variant_unref (pValue);

    pValue = g_variant_get_child_value (pParameters, 7);
    pNotification->nTimeout = g_variant_get_int32 (pValue);
    g_variant_unref (pValue);

    return pNotification;
}

static void notificationsMockMethodCall (GDBusConnection *pConnection G_GNUC_UNUSED, const gchar *sSender G_GNUC_UNUSED, const gchar *sObjectPath G_GNUC_UNUSED, const gchar *sInterfaceName G_GNUC_UNUSED, const gchar *sMethodName, GVariant *pParameters, GDBusMethodInvocation *pInvocation, gpointer pUserData)
{
    NotificationsMock *pMock = pUserData;
    gint nComparison = g_strcmp0 (sMethodName, "GetCapabilities");

    if (nComparison == 0)
    {
        GVariant *pCapabilities = g_variant_new_strv ((const gchar * const *) pMock->lCapabilities, -1);
        GVariant *pReply = g_variant_new ("(@as)", pCapabilities);
        g_dbus_method_invocation_return_value (pInvocation, pReply);

        return;
    }

    nComparison = g_strcmp0 (sMethodName, "GetServerInformation");

    if (nComparison == 0)
    {
        GVariant *pReply = g_variant_new ("(ssss)", "notification-mock", "Testing harness", "1.0", "1.1");
        g_dbus_method_invocation_return_value (pInvocation, pReply);

        return;
    }

    nComparison = g_strcmp0 (sMethodName, "Notify");

    if (nComparison == 0)
    {
        NotificationMockEntry *pNotification = notificationMockEntryNewFromParameters (pParameters);
        g_mutex_lock (&pMock->cMutex);
        pNotification->nId = pNotification->nReplaceId != 0 ? pNotification->nReplaceId : ++pMock->nNextId;
        guint nId = pNotification->nId;
        g_ptr_array_add (pMock->pNotifications, pNotification);
        g_mutex_unlock (&pMock->cMutex);

        GVariant *pReply = g_variant_new ("(u)", nId);
        g_dbus_method_invocation_return_value (pInvocation, pReply);

        return;
    }

    nComparison = g_strcmp0 (sMethodName, "CloseNotification");

    if (nComparison == 0)
    {
        GVariant *pValue = g_variant_get_child_value (pParameters, 0);
        guint nId = g_variant_get_uint32 (pValue);
        g_variant_unref (pValue);
        notificationsMockMarkClosed (pMock, nId);

        GVariant *pReply = g_variant_new ("()");
        g_dbus_method_invocation_return_value (pInvocation, pReply);

        return;
    }

    g_dbus_method_invocation_return_error (pInvocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD, "Unknown notification mock method: %s", sMethodName);
}

static void notificationsMockSetStartResult (NotificationsMock *pMock, gboolean bSuccess, GError *pError)
{
    g_mutex_lock (&pMock->cMutex);
    pMock->bStartSuccess = bSuccess;
    pMock->bStartComplete = TRUE;
    g_clear_error (&pMock->pStartError);
    pMock->pStartError = pError;
    g_cond_broadcast (&pMock->cCondition);
    g_mutex_unlock (&pMock->cMutex);
}

static gboolean notificationsMockStartReady (gpointer pUserData)
{
    NotificationsMock *pMock = pUserData;
    notificationsMockSetStartResult (pMock, TRUE, NULL);

    return G_SOURCE_REMOVE;
}

static gpointer notificationsMockThreadMain (gpointer pUserData)
{
    NotificationsMock *pMock = pUserData;
    g_main_context_push_thread_default (pMock->pContext);
    GError *pError = NULL;
    pMock->pNodeInfo = g_dbus_node_info_new_for_xml (m_sIntrospectionXml, &pError);
    GDBusInterfaceInfo *pInterface = NULL;

    if (pMock->pNodeInfo != NULL)
    {
        pInterface = g_dbus_node_info_lookup_interface (pMock->pNodeInfo, "org.freedesktop.Notifications");
        pMock->nRegistration = g_dbus_connection_register_object (pMock->pConnection, "/org/freedesktop/Notifications", pInterface, &m_cInterfaceVTable, pMock, NULL, &pError);
    }

    gboolean bSuccess = FALSE;

    if (pMock->nRegistration != 0)
    {
        pMock->bNameOwned = testDbusRequestName (pMock->pConnection, "org.freedesktop.Notifications", &pError);
        bSuccess = pMock->bNameOwned;
    }

    if (!bSuccess)
    {
        g_warning ("Unable to start notification mock: %s", pError != NULL ? pError->message : "unknown error");
        notificationsMockSetStartResult (pMock, FALSE, pError);
    }
    else
    {
        GSource *pSource = g_idle_source_new ();
        g_source_set_callback (pSource, notificationsMockStartReady, pMock, NULL);
        g_source_attach (pSource, pMock->pContext);
        g_source_unref (pSource);
        g_main_loop_run (pMock->pLoop);
    }

    g_main_context_pop_thread_default (pMock->pContext);

    return NULL;
}

NotificationsMock* notificationsMockNew (const gchar * const *lCapabilities)
{
    static const gchar *lDefaultCapabilities[] = {"actions", "body", "body-markup", "icon-static", "image/svg+xml", "private-synchronous", "append", "private-icon-only", "truncation", NULL};

    NotificationsMock *pMock = g_new0 (NotificationsMock, 1);
    m_cInterfaceVTable.method_call = notificationsMockMethodCall;
    pMock->lCapabilities = g_strdupv ((gchar **) (lCapabilities != NULL ? lCapabilities : lDefaultCapabilities));
    pMock->pNotifications = g_ptr_array_new_with_free_func (notificationMockEntryFree);
    g_mutex_init (&pMock->cMutex);
    g_cond_init (&pMock->cCondition);

    return pMock;
}

gboolean notificationsMockStart (NotificationsMock *pMock, GDBusConnection *pConnection, GError **pError)
{
    g_return_val_if_fail (pMock != NULL, FALSE);
    g_return_val_if_fail (G_IS_DBUS_CONNECTION (pConnection), FALSE);

    if (pMock->pConnection != NULL)
    {
        return TRUE;
    }

    pMock->pConnection = g_object_ref (pConnection);
    pMock->pContext = g_main_context_new ();
    pMock->pLoop = g_main_loop_new (pMock->pContext, FALSE);

    g_mutex_lock (&pMock->cMutex);
    pMock->bStartComplete = FALSE;
    pMock->bStartSuccess = FALSE;
    pMock->bNameOwned = FALSE;
    g_mutex_unlock (&pMock->cMutex);

    pMock->pThread = g_thread_new ("notification-mock", notificationsMockThreadMain, pMock);

    g_mutex_lock (&pMock->cMutex);

    while (!pMock->bStartComplete)
    {
        g_cond_wait (&pMock->cCondition, &pMock->cMutex);
    }

    gboolean bSuccess = pMock->bStartSuccess;

    if (!bSuccess && pError != NULL && pMock->pStartError != NULL)
    {
        *pError = g_error_copy (pMock->pStartError);
    }

    g_mutex_unlock (&pMock->cMutex);

    if (!bSuccess)
    {
        notificationsMockStop (pMock);
    }

    return bSuccess;
}

void notificationsMockStop (NotificationsMock *pMock)
{
    if (pMock == NULL || pMock->pConnection == NULL)
    {
        return;
    }

    if (pMock->bNameOwned)
    {
        testDbusReleaseName (pMock->pConnection, "org.freedesktop.Notifications", NULL);
        pMock->bNameOwned = FALSE;
    }

    if (pMock->nRegistration != 0)
    {
        g_dbus_connection_unregister_object (pMock->pConnection, pMock->nRegistration);
        pMock->nRegistration = 0;
    }

    if (pMock->pLoop != NULL)
    {
        g_main_loop_quit (pMock->pLoop);
    }

    if (pMock->pThread != NULL)
    {
        g_thread_join (pMock->pThread);
        pMock->pThread = NULL;
    }

    g_ptr_array_set_size (pMock->pNotifications, 0);
    g_clear_pointer (&pMock->pNodeInfo, g_dbus_node_info_unref);
    g_clear_pointer (&pMock->pLoop, g_main_loop_unref);
    g_clear_pointer (&pMock->pContext, g_main_context_unref);
    g_clear_object (&pMock->pConnection);
}

void notificationsMockFree (NotificationsMock *pMock)
{
    if (pMock == NULL)
    {
        return;
    }

    notificationsMockStop (pMock);
    g_clear_pointer (&pMock->pNotifications, g_ptr_array_unref);
    g_clear_pointer (&pMock->lCapabilities, g_strfreev);
    g_clear_error (&pMock->pStartError);
    g_cond_clear (&pMock->cCondition);
    g_mutex_clear (&pMock->cMutex);
    g_free (pMock);
}

GPtrArray* notificationsMockGetNotifications (NotificationsMock *pMock)
{
    GPtrArray *pCopy = g_ptr_array_new_with_free_func (notificationMockEntryFree);

    g_return_val_if_fail (pMock != NULL, pCopy);
    g_mutex_lock (&pMock->cMutex);

    for (guint nIndex = 0; nIndex < pMock->pNotifications->len; nIndex++)
    {
        NotificationMockEntry *pNotification = g_ptr_array_index (pMock->pNotifications, nIndex);
        NotificationMockEntry *pEntry = notificationMockEntryCopy (pNotification);
        g_ptr_array_add (pCopy, pEntry);
    }

    g_mutex_unlock (&pMock->cMutex);

    return pCopy;
}

void notificationsMockClearNotifications (NotificationsMock *pMock)
{
    g_return_if_fail (pMock != NULL);

    g_mutex_lock (&pMock->cMutex);
    g_ptr_array_set_size (pMock->pNotifications, 0);
    g_mutex_unlock (&pMock->cMutex);
}

void notificationsMockInvokeAction (NotificationsMock *pMock, guint nId, const gchar *sAction)
{
    g_return_if_fail (pMock != NULL);
    g_return_if_fail (pMock->pConnection != NULL);
    g_return_if_fail (sAction != NULL);

    GVariant *pParameters = g_variant_new ("(us)", nId, sAction);
    gboolean bEmitted = g_dbus_connection_emit_signal (pMock->pConnection, NULL, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "ActionInvoked", pParameters, NULL);
    g_assert_true (bEmitted);
}

void notificationsMockCloseNotification (NotificationsMock *pMock, guint nId, guint nReason)
{
    g_return_if_fail (pMock != NULL);
    g_return_if_fail (pMock->pConnection != NULL);

    notificationsMockMarkClosed (pMock, nId);

    GVariant *pParameters = g_variant_new ("(uu)", nId, nReason);
    gboolean bEmitted = g_dbus_connection_emit_signal (pMock->pConnection, NULL, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "NotificationClosed", pParameters, NULL);
    g_assert_true (bEmitted);
}
