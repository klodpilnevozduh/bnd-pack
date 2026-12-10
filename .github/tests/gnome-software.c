#include <gnome-software.h>
#ifdef BND_GS_LEGACY_API
+#define BND_GS_NO_EVENT
+#else
+#define BND_GS_NO_EVENT NULL, NULL,
+#endif
static void
complete (GObject *object, GAsyncResult *result, gpointer user_data)
{
	(void) object;
	*(GAsyncResult **) user_data = g_object_ref (result);
}

static GAsyncResult *
wait_for_result (GAsyncResult **result)
{
	while (*result == NULL)
		g_main_context_iteration (NULL, TRUE);
	return g_steal_pointer (result);
}

static void
check_installed_count (GsPlugin *plugin, guint count)
{
	GsPluginClass *api = GS_PLUGIN_GET_CLASS (plugin);
	g_autoptr(GsAppQuery) query = gs_app_query_new ("is-installed", GS_APP_QUERY_TRISTATE_TRUE, NULL);
	g_autoptr(GAsyncResult) result = NULL;
	g_autoptr(GError) error = NULL;

	api->list_apps_async (plugin, query, 0, BND_GS_NO_EVENT NULL, complete, &result);
	g_autoptr(GAsyncResult) completed = wait_for_result (&result);
	g_autoptr(GsAppList) apps = api->list_apps_finish (plugin, completed, &error);
	g_assert_no_error (error);
	g_assert_cmpuint (gs_app_list_length (apps), ==, count);
}

int
main (int argc, char **argv)
{
	g_assert_cmpint (argc, ==, 3);
	GModule *module = g_module_open (argv[1], G_MODULE_BIND_LOCAL);
	if (module == NULL)
		g_error ("Unable to load BND plugin: %s", g_module_error ());
	GType (*query_type) (void) = NULL;
	g_assert_true (g_module_symbol (module, "gs_plugin_query_type", (gpointer *) &query_type));

	g_autoptr(GError) error = NULL;
	g_autoptr(GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
	g_assert_no_error (error);
	/* BND does not call system services for the package used in this test. */
	g_autoptr(GsPlugin) plugin = g_object_new (query_type (),
	                                         "session-bus-connection", bus,
	                                         "system-bus-connection", bus, NULL);
	GsPluginClass *api = GS_PLUGIN_GET_CLASS (plugin);
	g_autoptr(GFile) file = g_file_new_for_path (argv[2]);
	g_autoptr(GAsyncResult) result = NULL;

	api->file_to_app_async (plugin, file, 0, BND_GS_NO_EVENT NULL, complete, &result);
	g_autoptr(GAsyncResult) inspected = wait_for_result (&result);
	g_autoptr(GsAppList) apps = api->file_to_app_finish (plugin, inspected, &error);
	g_assert_no_error (error);
	g_assert_cmpuint (gs_app_list_length (apps), ==, 1);
	GsApp *app = gs_app_list_index (apps, 0);
	g_assert_cmpstr (gs_app_get_id (app), ==, "bnd-bnd-ci.desktop");
	g_assert_cmpint (gs_app_get_state (app), ==, GS_APP_STATE_AVAILABLE_LOCAL);
	check_installed_count (plugin, 0);

	api->install_apps_async (plugin, apps, 0, NULL, NULL, BND_GS_NO_EVENT NULL, NULL, NULL, complete, &result)
	g_autoptr(GAsyncResult) installed = wait_for_result (&result);
	gboolean installed_ok = api->install_apps_finish (plugin, installed, &error);
	g_assert_no_error (error);
	g_assert_true (installed_ok);
	g_assert_cmpint (gs_app_get_state (app), ==, GS_APP_STATE_INSTALLED);
	g_assert_cmpstr (gs_app_get_version (app), ==, "1.0");
	check_installed_count (plugin, 1);

	api->uninstall_apps_async (plugin, apps, 0, NULL, NULL, BND_GS_NO_EVENT NULL, NULL, NULL, complete, &result)
	g_autoptr(GAsyncResult) removed = wait_for_result (&result);
	gboolean removed_ok = api->uninstall_apps_finish (plugin, removed, &error);
	g_assert_no_error (error);
	g_assert_true (removed_ok);
	g_assert_cmpint (gs_app_get_state (app), ==, GS_APP_STATE_AVAILABLE_LOCAL);
	check_installed_count (plugin, 0);

	while (g_main_context_iteration (NULL, FALSE))
		;
	return 0;
}
