#pragma once

#include "options.h"
#include "volume-control.h"

G_BEGIN_DECLS

#define VOLUME_CONTROL_MOCK_TYPE (volumeControlMock_get_type ())
#define VOLUME_CONTROL_MOCK(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_CONTROL_MOCK_TYPE, VolumeControlMock))

typedef struct
{
    gboolean bMockMute;
    VolumeControlActiveOutput eActiveOutput;
} VolumeControlMockPrivate;

typedef struct
{
    VolumeControl cParent;
    VolumeControlMockPrivate *pPrivate;
} VolumeControlMock;

typedef struct
{
    VolumeControlClass cParent;
} VolumeControlMockClass;

GType volumeControlMock_get_type (void) G_GNUC_CONST;
VolumeControlMock* volumeControlMock_new (Options *pOptions);
void volumeControlMockSetActiveOutput (VolumeControlMock *self, VolumeControlActiveOutput eOutput);

G_END_DECLS
