#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define OPTIONS_TYPE (options_get_type ())
#define OPTIONS(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), OPTIONS_TYPE, Options))
#define IS_OPTIONS(pObject) (G_TYPE_CHECK_INSTANCE_TYPE ((pObject), OPTIONS_TYPE))

typedef struct
{
    gdouble fMaxVolume;
    guint nLoudVolume;
    gboolean bLoudWarningEnabled;
    GSettings *pSettings;
    gulong nChangedId;
    GSettings *pDesktopSettings;
    const gchar *sDesktopSettingsKey;
    gulong nDesktopSettingsChangedId;
} OptionsPrivate;

typedef struct
{
    GObject cParent;
    OptionsPrivate *pPrivate;
} Options;

typedef struct
{
    GObjectClass cParent;
} OptionsClass;

GType options_get_type (void) G_GNUC_CONST;
gdouble optionsGetMaxVolume (Options *self);
void optionsSetMaxVolume (Options *self, gdouble fVolume);
guint optionsGetLoudVolume (Options *self);
void optionsSetLoudVolume (Options *self, guint nVolume);
gboolean optionsGetLoudWarningEnabled (Options *self);
void optionsSetLoudWarningEnabled (Options *self, gboolean bEnabled);
gint64 optionsGetWarningVolumeApprovedUntil (Options *self);
void optionsSetWarningVolumeApprovedUntil (Options *self, gint64 nExpiresAt);
Options* options_new (void);

G_END_DECLS
