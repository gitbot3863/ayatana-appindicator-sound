#include "test-dbus.h"

TestDbus* testDbusNew (void)
{
    TestDbus *pBus = g_new0 (TestDbus, 1);
    pBus->pSessionBus = g_test_dbus_new (G_TEST_DBUS_NONE);
    g_test_dbus_up (pBus->pSessionBus);
    const gchar *sSessionBusAddress = g_test_dbus_get_bus_address (pBus->pSessionBus);
    pBus->sSessionBusAddress = g_strdup (sSessionBusAddress);

    return pBus;
}

void testDbusFree (TestDbus *pBus)
{
    g_return_if_fail (pBus != NULL);

    g_test_dbus_down (pBus->pSessionBus);
    g_clear_object (&pBus->pSessionBus);
    g_clear_pointer (&pBus->sSessionBusAddress, g_free);
    g_free (pBus);
}

GDBusConnection* testDbusConnect (TestDbus *pBus, GBusType eBusType, GError **pError)
{
    g_return_val_if_fail (pBus != NULL, NULL);

    const gchar *sBusAddress = NULL;

    if (eBusType == G_BUS_TYPE_SESSION)
    {
        sBusAddress = pBus->sSessionBusAddress;
    }
    else
    {
        g_set_error_literal (pError, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Only the private session bus is available in this test environment");

        return NULL;
    }

    GDBusConnection *pConnection = g_dbus_connection_new_for_address_sync (sBusAddress, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, pError);

    if (pConnection != NULL)
    {
        g_dbus_connection_set_exit_on_close (pConnection, FALSE);
    }

    return pConnection;
}

gboolean testDbusRequestName (GDBusConnection *pConnection, const gchar *sName, GError **pError)
{
    g_return_val_if_fail (G_IS_DBUS_CONNECTION (pConnection), FALSE);
    g_return_val_if_fail (sName != NULL, FALSE);

    GVariant *pParameters = g_variant_new ("(su)", sName, 4u);
    GVariant *pResult = g_dbus_connection_call_sync (pConnection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", pParameters, G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, pError);

    if (pResult == NULL)
    {
        return FALSE;
    }

    guint nResult = 0;
    g_variant_get (pResult, "(u)", &nResult);
    g_variant_unref (pResult);

    if (nResult == 1 || nResult == 4)
    {
        return TRUE;
    }

    g_set_error (pError, G_IO_ERROR, G_IO_ERROR_EXISTS, "D-Bus name '%s' is already owned", sName);

    return FALSE;
}

gboolean testDbusReleaseName (GDBusConnection *pConnection, const gchar *sName, GError **pError)
{
    g_return_val_if_fail (G_IS_DBUS_CONNECTION (pConnection), FALSE);
    g_return_val_if_fail (sName != NULL, FALSE);

    GVariant *pParameters = g_variant_new ("(s)", sName);
    GVariant *pResult = g_dbus_connection_call_sync (pConnection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ReleaseName", pParameters, G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, pError);

    if (pResult == NULL)
    {
        return FALSE;
    }

    guint nResult = 0;
    g_variant_get (pResult, "(u)", &nResult);
    g_variant_unref (pResult);

    return nResult == 1 || nResult == 2;
}

gboolean testDbusWaitForName (GDBusConnection *pConnection, const gchar *sName, guint nTimeoutMs, GError **pError)
{
    g_return_val_if_fail (G_IS_DBUS_CONNECTION (pConnection), FALSE);
    g_return_val_if_fail (sName != NULL, FALSE);

    gint64 nNow = g_get_monotonic_time ();
    gint64 nDeadline = nNow + ((gint64) nTimeoutMs * 1000);

    while (nNow < nDeadline)
    {
        GVariant *pParameters = g_variant_new ("(s)", sName);
        GVariant *pResult = g_dbus_connection_call_sync (pConnection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", pParameters, G_VARIANT_TYPE ("(b)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, pError);

        if (pResult == NULL)
        {
            return FALSE;
        }

        gboolean bHasOwner = FALSE;
        g_variant_get (pResult, "(b)", &bHasOwner);
        g_variant_unref (pResult);

        if (bHasOwner)
        {
            return TRUE;
        }

        g_usleep (10 * 1000);
        nNow = g_get_monotonic_time ();
    }

    g_set_error (pError, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "Timed out waiting for D-Bus name '%s'", sName);

    return FALSE;
}
