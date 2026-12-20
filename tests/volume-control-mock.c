#include "volume-control-mock.h"

enum
{
    MOCK_PROP_0,
    MOCK_PROP_MOCK_MUTE,
    MOCK_N_PROPERTIES
};

static GParamSpec *m_lProperties[MOCK_N_PROPERTIES];

G_DEFINE_TYPE_WITH_PRIVATE (VolumeControlMock, volumeControlMock, VOLUME_CONTROL_TYPE)

static gboolean getMute (VolumeControl *self)
{
    return VOLUME_CONTROL_MOCK (self)->pPrivate->bMockMute;
}

static VolumeControlActiveOutput getActiveOutput (VolumeControl *self)
{
    return VOLUME_CONTROL_MOCK (self)->pPrivate->eActiveOutput;
}

static void getProperty (GObject *pObject, guint nPropertyId, GValue *pValue, GParamSpec *pSpec)
{
    VolumeControlMock *self = VOLUME_CONTROL_MOCK (pObject);

    switch (nPropertyId)
    {
        case MOCK_PROP_MOCK_MUTE:
        {
            g_value_set_boolean (pValue, self->pPrivate->bMockMute);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void setMockMute (VolumeControlMock *self, gboolean bMute)
{
    if (self->pPrivate->bMockMute == bMute)
    {
        return;
    }

    self->pPrivate->bMockMute = bMute;
    g_object_notify_by_pspec (G_OBJECT (self), m_lProperties[MOCK_PROP_MOCK_MUTE]);
    g_object_notify (G_OBJECT (self), "mute");
}

static void setProperty (GObject *pObject, guint nPropertyId, const GValue *pValue, GParamSpec *pSpec)
{
    VolumeControlMock *self = VOLUME_CONTROL_MOCK (pObject);

    switch (nPropertyId)
    {
        case MOCK_PROP_MOCK_MUTE:
        {
            gboolean bMute = g_value_get_boolean (pValue);
            setMockMute (self, bMute);

            break;
        }
        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (self, nPropertyId, pSpec);

            break;
        }
    }
}

static void volumeControlMock_class_init (VolumeControlMockClass *pClass)
{
    GObjectClass *pObjectClass = G_OBJECT_CLASS (pClass);
    VolumeControlClass *pControlClass = VOLUME_CONTROL_CLASS (pClass);
    pObjectClass->get_property = getProperty;
    pObjectClass->set_property = setProperty;
    pControlClass->getMute = getMute;
    pControlClass->getActiveOutput = getActiveOutput;

    m_lProperties[MOCK_PROP_MOCK_MUTE] = g_param_spec_boolean ("mock-mute", "Mock mute", "Mock mute state", FALSE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties (pObjectClass, MOCK_N_PROPERTIES, m_lProperties);
}

static void volumeControlMock_init (VolumeControlMock *self)
{
    self->pPrivate = volumeControlMock_get_instance_private (self);
    self->pPrivate->eActiveOutput = VOLUME_CONTROL_ACTIVE_OUTPUT_SPEAKERS;
    g_object_set (self, "ready", TRUE, NULL);
}

VolumeControlMock* volumeControlMock_new (Options *pOptions)
{
    VolumeControlMock *pMock = g_object_new (VOLUME_CONTROL_MOCK_TYPE, NULL);
    volumeControlSetOptions (VOLUME_CONTROL (pMock), pOptions);

    return pMock;
}

void volumeControlMockSetActiveOutput (VolumeControlMock *self, VolumeControlActiveOutput eOutput)
{
    if (self->pPrivate->eActiveOutput == eOutput)
    {
        return;
    }

    self->pPrivate->eActiveOutput = eOutput;
    volumeControlEmitActiveOutputChanged (VOLUME_CONTROL (self), eOutput);
}
