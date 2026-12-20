#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
    gchar *sAppName;
    guint nReplaceId;
    gchar *sAppIcon;
    gchar *sSummary;
    gchar *sBody;
    guint nId;
    GPtrArray *pActions;
    gint nTimeout;
    gboolean bClosed;
} NotificationMockEntry;

typedef struct
{
    GDBusConnection *pConnection;
    GDBusNodeInfo *pNodeInfo;
    guint nRegistration;
    gchar **lCapabilities;
    GPtrArray *pNotifications;
    GMainContext *pContext;
    GMainLoop *pLoop;
    GThread *pThread;
    GMutex cMutex;
    GCond cCondition;
    gboolean bNameOwned;
    gboolean bStartComplete;
    gboolean bStartSuccess;
    guint nNextId;
    GError *pStartError;
} NotificationsMock;

NotificationsMock* notificationsMockNew (const gchar * const *lCapabilities);
gboolean notificationsMockStart (NotificationsMock *self, GDBusConnection *pConnection, GError **pError);
void notificationsMockStop (NotificationsMock *self);
void notificationsMockFree (NotificationsMock *self);
GPtrArray* notificationsMockGetNotifications (NotificationsMock *self);
void notificationsMockClearNotifications (NotificationsMock *self);
void notificationsMockInvokeAction (NotificationsMock *self, guint nId, const gchar *sAction);
void notificationsMockCloseNotification (NotificationsMock *self, guint nId, guint nReason);

G_END_DECLS
