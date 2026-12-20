#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define ACCOUNTS_SERVICE_ACCESS_TYPE (accountsServiceAccess_get_type ())
#define ACCOUNTS_SERVICE_ACCESS(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), ACCOUNTS_SERVICE_ACCESS_TYPE, AccountsServiceAccess))
#define IS_ACCOUNTS_SERVICE_ACCESS(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), ACCOUNTS_SERVICE_ACCESS_TYPE))

typedef struct
{
    GDBusProxy *pUserProxy;
    GDBusProxy *pGreeterProxy;
    GCancellable *pCancellable;
    gdouble fVolume;
    gboolean bMute;
    guint nGeneration;
} AccountsServiceAccessPrivate;

typedef struct
{
    GObject cParent;
    AccountsServiceAccessPrivate *pPrivate;
} AccountsServiceAccess;

typedef struct
{
    GObjectClass cParent;
} AccountsServiceAccessClass;

GType accountsServiceAccess_get_type (void) G_GNUC_CONST;
AccountsServiceAccess* accountsServiceAccess_new (void);
gboolean accountsServiceAccessGetMute (AccountsServiceAccess *self);
void accountsServiceAccessSetMute (AccountsServiceAccess *self, gboolean bMute);
gdouble accountsServiceAccessGetVolume (AccountsServiceAccess *self);
void accountsServiceAccessSetVolume (AccountsServiceAccess *self, gdouble fVolume);

G_END_DECLS
