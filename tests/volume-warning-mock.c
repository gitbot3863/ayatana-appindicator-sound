#include "volume-warning-mock.h"

G_DEFINE_TYPE (VolumeWarningMock, volumeWarningMock, VOLUME_WARNING_TYPE)

static void setOutputVolumeVirtual (VolumeWarning *self G_GNUC_UNUSED, pa_volume_t nVolume)
{
    g_message ("volume-warning-mock setting output volume to %d", (gint) nVolume);
}

static void volumeWarningMock_class_init (VolumeWarningMockClass *pClass)
{
    VOLUME_WARNING_CLASS (pClass)->soundSystemSetOutputVolume = setOutputVolumeVirtual;
}

static void volumeWarningMock_init (VolumeWarningMock *self G_GNUC_UNUSED)
{
}

VolumeWarningMock* volumeWarningMock_new (Options *pOptions)
{
    VolumeWarningMock *pMock = g_object_new (VOLUME_WARNING_MOCK_TYPE, NULL);
    volumeWarningInitialize (VOLUME_WARNING (pMock), pOptions);

    return pMock;
}

void volumeWarningMockSetHighVolume (VolumeWarningMock *self, gboolean bHighVolume)
{
    volumeWarningSetHighVolume (VOLUME_WARNING (self), bHighVolume);
}

void volumeWarningMockSetMultimediaActive (VolumeWarningMock *self, gboolean bActive)
{
    volumeWarningSetMultimediaActive (VOLUME_WARNING (self), bActive);
}

void volumeWarningMockSetOutputVolume (VolumeWarningMock *self, pa_volume_t nVolume)
{
    volumeWarningSetOutputVolume (VOLUME_WARNING (self), nVolume);
}

void volumeWarningMockSetApproved (VolumeWarningMock *self, gboolean bApproved)
{
    volumeWarningSetApproved (VOLUME_WARNING (self), bApproved);
}

gboolean volumeWarningMockIsApproved (VolumeWarningMock *self)
{
    gboolean bApproved = volumeWarningGetApproved (VOLUME_WARNING (self));

    return bApproved;
}
