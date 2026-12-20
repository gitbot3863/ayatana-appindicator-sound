#pragma once

#include "volume-control.h"
#include <libnotify/notify.h>

G_BEGIN_DECLS

#define NOTIFICATION_TYPE (notification_get_type ())
#define NOTIFICATION(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), NOTIFICATION_TYPE, Notification))
#define IS_NOTIFICATION(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), NOTIFICATION_TYPE))

typedef enum
{
    NOTIFICATION_RESPONSE_CANCEL,
    NOTIFICATION_RESPONSE_OK
} NotificationResponse;

typedef enum
{
    NOTIFICATION_KIND_INFO,
    NOTIFICATION_KIND_WARNING
} NotificationKind;

typedef struct
{
    NotifyNotification *pNotification;
    guint nWatchId;
    NotificationKind eKind;
    gboolean bResponseHandled;
    gulong nWarnClosedHandler;
    gboolean bSupportsActions;
} NotificationPrivate;

typedef struct
{
    GObject cParent;
    NotificationPrivate *pPrivate;
} Notification;

typedef struct
{
    GObjectClass cParent;
} NotificationClass;

GType notification_get_type (void) G_GNUC_CONST;
void notificationClose (Notification *self);
Notification* notification_new (NotificationKind eKind);
const gchar* notificationIcon (gdouble fVolume, gboolean bHighVolume);
void notificationShowInfo (Notification *self, VolumeControlActiveOutput eOutput, gdouble fVolume, gboolean bHighVolume);
gboolean notificationShowWarning (Notification *self);

G_END_DECLS
