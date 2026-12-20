#pragma once

#include "volume-warning.h"

G_BEGIN_DECLS

#define VOLUME_WARNING_MOCK_TYPE (volumeWarningMock_get_type ())
#define VOLUME_WARNING_MOCK(pObject) (G_TYPE_CHECK_INSTANCE_CAST ((pObject), VOLUME_WARNING_MOCK_TYPE, VolumeWarningMock))

typedef struct
{
    VolumeWarning cParent;
} VolumeWarningMock;

typedef struct
{
    VolumeWarningClass cParent;
} VolumeWarningMockClass;

GType volumeWarningMock_get_type (void) G_GNUC_CONST;
VolumeWarningMock* volumeWarningMock_new (Options *pOptions);
void volumeWarningMockSetHighVolume (VolumeWarningMock *self, gboolean bHighVolume);
void volumeWarningMockSetMultimediaActive (VolumeWarningMock *self, gboolean bActive);
void volumeWarningMockSetOutputVolume (VolumeWarningMock *self, pa_volume_t nVolume);
void volumeWarningMockSetApproved (VolumeWarningMock *self, gboolean bApproved);
gboolean volumeWarningMockIsApproved (VolumeWarningMock *self);

G_END_DECLS
