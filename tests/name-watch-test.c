#include <gio/gio.h>
#include "bus-watch-namespace.h"

typedef struct
{
    GTestDBus *pTestBus;
} NameWatchFixture;

typedef struct
{
    guint nAppeared;
    guint nVanished;
} NameWatchCounts;

static void nameWatchFixtureSetup (NameWatchFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    pFixture->pTestBus = g_test_dbus_new (G_TEST_DBUS_NONE);
    g_test_dbus_up (pFixture->pTestBus);
}

static void nameWatchFixtureTeardown (NameWatchFixture *pFixture, gconstpointer pData G_GNUC_UNUSED)
{
    g_test_dbus_down (pFixture->pTestBus);
    g_clear_object (&pFixture->pTestBus);
}

static gboolean onTimeout (gpointer pUserData)
{
    GMainLoop *pLoop = pUserData;
    g_main_loop_quit (pLoop);

    return G_SOURCE_REMOVE;
}

static void runLoopFor (guint nMilliseconds)
{
    GMainLoop *pLoop = g_main_loop_new (NULL, FALSE);
    g_timeout_add (nMilliseconds, onTimeout, pLoop);
    g_main_loop_run (pLoop);
    g_main_loop_unref (pLoop);
}

static void onAppearedSimple (GDBusConnection *pBus G_GNUC_UNUSED, const gchar *sName G_GNUC_UNUSED, const gchar *sOwner G_GNUC_UNUSED, gpointer pUserData)
{
    NameWatchCounts *pCounts = pUserData;
    pCounts->nAppeared++;
}

static void onVanishedSimple (GDBusConnection *pBus G_GNUC_UNUSED, const gchar *sName G_GNUC_UNUSED, gpointer pUserData)
{
    NameWatchCounts *pCounts = pUserData;
    pCounts->nVanished++;
}

static void testBaseWatch (NameWatchFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    NameWatchCounts cCounts = {0};
    guint nWatch = busWatchNamespace (G_BUS_TYPE_SESSION, "com.foo", onAppearedSimple, onVanishedSimple, &cCounts, NULL);
    g_assert_cmpuint (nWatch, !=, 0);
    guint nName1 = g_bus_own_name (G_BUS_TYPE_SESSION, "com.foo.bar", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL, NULL);
    guint nName2 = g_bus_own_name (G_BUS_TYPE_SESSION, "com.foo.bar_too", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL, NULL);

    runLoopFor (100);
    g_assert_cmpuint (cCounts.nAppeared, ==, 2);

    g_bus_unown_name (nName1);
    g_bus_unown_name (nName2);
    runLoopFor (100);
    g_assert_cmpuint (cCounts.nVanished, ==, 2);

    busUnwatchNamespace (nWatch);
}

static void testNonMatches (NameWatchFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    NameWatchCounts cCounts = {0};
    guint nWatch = busWatchNamespace (G_BUS_TYPE_SESSION, "com.foo", onAppearedSimple, onVanishedSimple, &cCounts, NULL);
    guint nName1 = g_bus_own_name (G_BUS_TYPE_SESSION, "com.foobar.bar", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL, NULL);
    guint nName2 = g_bus_own_name (G_BUS_TYPE_SESSION, "com.bar.com.foo", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL, NULL);

    runLoopFor (100);
    g_assert_cmpuint (cCounts.nAppeared, ==, 0);

    g_bus_unown_name (nName1);
    g_bus_unown_name (nName2);
    runLoopFor (100);
    g_assert_cmpuint (cCounts.nVanished, ==, 0);

    busUnwatchNamespace (nWatch);
}

static void testStartupNames (NameWatchFixture *pFixture G_GNUC_UNUSED, gconstpointer pData G_GNUC_UNUSED)
{
    NameWatchCounts cCounts = {0};
    guint nName = g_bus_own_name (G_BUS_TYPE_SESSION, "com.foo.bar", G_BUS_NAME_OWNER_FLAGS_NONE, NULL, NULL, NULL, NULL, NULL);
    runLoopFor (100);

    guint nWatch = busWatchNamespace (G_BUS_TYPE_SESSION, "com.foo", onAppearedSimple, onVanishedSimple, &cCounts, NULL);
    runLoopFor (100);
    g_assert_cmpuint (cCounts.nAppeared, ==, 1);

    g_bus_unown_name (nName);
    runLoopFor (100);
    g_assert_cmpuint (cCounts.nVanished, ==, 1);

    busUnwatchNamespace (nWatch);
}

int main (int nArgc, char **pArgv)
{
    g_test_init (&nArgc, &pArgv, NULL);
    g_test_add ("/name-watch/base-watch", NameWatchFixture, NULL, nameWatchFixtureSetup, testBaseWatch, nameWatchFixtureTeardown);
    g_test_add ("/name-watch/non-matches", NameWatchFixture, NULL, nameWatchFixtureSetup, testNonMatches, nameWatchFixtureTeardown);
    g_test_add ("/name-watch/startup-names", NameWatchFixture, NULL, nameWatchFixtureSetup, testStartupNames, nameWatchFixtureTeardown);

    gint nResult = g_test_run ();

    return nResult;
}
