#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

guint busWatchNamespace (GBusType eBusType, const gchar *sNameSpace, GBusNameAppearedCallback pAppearedHandler, GBusNameVanishedCallback pVanishedHandler, gpointer pUserData, GDestroyNotify pUserDataDestroy);
void busUnwatchNamespace (guint nId);

G_END_DECLS
