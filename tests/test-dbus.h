#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
    GTestDBus *pSessionBus;
    gchar *sSessionBusAddress;
} TestDbus;

TestDbus* testDbusNew (void);
void testDbusFree (TestDbus *pEnvironment);
GDBusConnection* testDbusConnect (TestDbus *pEnvironment, GBusType eBusType, GError **pError);
gboolean testDbusRequestName (GDBusConnection *pConnection, const gchar *sName, GError **pError);
gboolean testDbusReleaseName (GDBusConnection *pConnection, const gchar *sName, GError **pError);
gboolean testDbusWaitForName (GDBusConnection *pConnection, const gchar *sName, guint nTimeoutMs, GError **pError);

G_END_DECLS
