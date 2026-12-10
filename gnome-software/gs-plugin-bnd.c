/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <gnome-software.h>
#include <gio/gdesktopappinfo.h>
#include <json-glib/json-glib.h>
#include <string.h>
/* GNOME Software 49 added event callbacks and split the refine flags. */
#ifdef BND_GS_LEGACY_API
#define BND_GS_EVENT_PARAMETERS
#else
#define BND_GS_EVENT_PARAMETERS GsPluginEventCallback event_callback, gpointer event_data,
#endif

typedef struct {
	GsPlugin parent;
} GsPluginBnd;

typedef struct {
	GsPluginClass parent_class;
} GsPluginBndClass;

G_DEFINE_TYPE (GsPluginBnd, gs_plugin_bnd, GS_TYPE_PLUGIN)

static gchar *
find_bnd (void)
{
#ifdef BND_COMMAND
	return g_strdup (BND_COMMAND);
#else
	g_autofree gchar *local = g_build_filename (g_get_home_dir (), ".local", "bin", "bnd", NULL);
	if (g_file_test (local, G_FILE_TEST_IS_REGULAR) &&
	    g_file_test (local, G_FILE_TEST_IS_EXECUTABLE))
		return g_steal_pointer (&local);
	return g_find_program_in_path ("bnd");
#endif
}

static GSubprocess *
start_bnd (const gchar * const *args, GError **error)
{
	g_autofree gchar *command = find_bnd ();
	g_autoptr(GPtrArray) argv = g_ptr_array_new ();

	if (command == NULL) {
		g_set_error_literal (error, GS_PLUGIN_ERROR, GS_PLUGIN_ERROR_NOT_SUPPORTED,
		                     "Install BND in ~/.local/bin or add bnd to PATH.");
		return NULL;
	}
	g_ptr_array_add (argv, command);
	for (guint i = 0; args[i] != NULL; i++)
		g_ptr_array_add (argv, (gpointer) args[i]);
	g_ptr_array_add (argv, NULL);
	return g_subprocess_newv ((const gchar * const *) argv->pdata,
	                          G_SUBPROCESS_FLAGS_STDOUT_PIPE |
	                          G_SUBPROCESS_FLAGS_STDERR_PIPE, error);
}

static gboolean
finish_bnd (GSubprocess *process, GAsyncResult *result, gchar **output, GError **error)
{
	g_autofree gchar *out = NULL;
	g_autofree gchar *diagnostic = NULL;

	if (!g_subprocess_communicate_utf8_finish (process, result, &out, &diagnostic, error))
		return FALSE;

	if (!g_subprocess_get_successful (process)) {
		const gchar *message = g_strstrip (diagnostic);
		if (*message == '\0')
			message = g_strstrip (out);
		g_set_error_literal (error, GS_PLUGIN_ERROR, GS_PLUGIN_ERROR_FAILED,
		                     *message != '\0' ? message : "BND command failed");
		return FALSE;
	}

	if (output != NULL)
		*output = g_steal_pointer (&out);
	return TRUE;
}

static const gchar *
manifest_string (JsonObject *manifest, const gchar *field)
{
	JsonNode *node = json_object_get_member (manifest, field);
	return node != NULL && json_node_get_value_type (node) == G_TYPE_STRING
	       ? json_node_get_string (node) : NULL;
}

static gboolean
valid_package_id (const gchar *id)
{
	return id != NULL && g_regex_match_simple ("\\A[a-z0-9][a-z0-9._-]{0,199}\\z", id, 0, 0);
}

static void
set_app_icon (GsApp *app, gboolean installed)
{
	g_autoptr(GDesktopAppInfo) desktop = NULL;
	g_autoptr(GIcon) fallback = NULL;
	GIcon *icon = NULL;

	if (installed) {
		g_autofree gchar *path = g_build_filename (g_get_user_data_dir (), "applications",
		                                          gs_app_get_id (app), NULL);
		desktop = g_desktop_app_info_new_from_filename (path);
		if (desktop != NULL)
			icon = g_app_info_get_icon (G_APP_INFO (desktop));
	}
	if (icon == NULL) {
		fallback = g_themed_icon_new ("application-x-executable");
		icon = fallback;
	}
	gs_app_remove_all_icons (app);
	gs_app_add_icon (app, icon);
}

static GsApp *
create_app (GsPlugin *plugin, const gchar *package_id, const gchar *name,
            const gchar *version, GsAppState state)
{
	g_autofree gchar *desktop_id = g_strdup_printf ("bnd-%s.desktop", package_id);
	GsApp *app = gs_app_new (desktop_id);

	gs_app_set_management_plugin (app, plugin);
	gs_app_set_kind (app, AS_COMPONENT_KIND_DESKTOP_APP);
	gs_app_set_scope (app, AS_COMPONENT_SCOPE_USER);
	gs_app_set_bundle_kind (app, AS_BUNDLE_KIND_PACKAGE);
	gs_app_set_origin (app, "bnd");
	gs_app_set_origin_ui (app, "BND");
	gs_app_set_metadata (app, "GnomeSoftware::Creator", gs_plugin_get_name (plugin));
	gs_app_set_metadata (app, "GnomeSoftware::PackagingFormat", "BND");
	gs_app_set_metadata (app, "Bnd::PackageId", package_id);
	gs_app_set_launchable (app, AS_LAUNCHABLE_KIND_DESKTOP_ID, desktop_id);
	gs_app_set_name (app, GS_APP_QUALITY_NORMAL, name);
	gs_app_set_summary (app, GS_APP_QUALITY_NORMAL, "BND application");
	if (version != NULL)
		gs_app_set_version (app, version);
	set_app_icon (app, state == GS_APP_STATE_INSTALLED);
	gs_app_set_state (app, state);
	return app;
}

static GsApp *
installed_app_for_id (GsPlugin *plugin, const gchar *desktop_id)
{
	const gchar *data_dir = g_get_user_data_dir ();
	g_autofree gchar *id = NULL;
	g_autofree gchar *manifest_path = NULL;
	g_autoptr(JsonParser) parser = json_parser_new ();
	JsonNode *root;
	JsonObject *manifest;

	if (desktop_id == NULL || !g_str_has_prefix (desktop_id, "bnd-") ||
	    !g_str_has_suffix (desktop_id, ".desktop") || strlen (desktop_id) <= 4 + strlen (".desktop"))
		return NULL;

	id = g_strndup (desktop_id + 4, strlen (desktop_id) - 4 - strlen (".desktop"));
	if (!valid_package_id (id))
		return NULL;
	manifest_path = g_build_filename (data_dir, "bnd", "apps", id, ".bnd-manifest.json", NULL);

	if (!g_file_test (manifest_path, G_FILE_TEST_IS_REGULAR)) {
		g_autofree gchar *app_dir = g_path_get_dirname (manifest_path);
		g_autofree gchar *launcher = g_build_filename (data_dir, "applications", desktop_id, NULL);
		g_autoptr(GDesktopAppInfo) desktop = g_desktop_app_info_new_from_filename (launcher);
		if (desktop != NULL && g_file_test (app_dir, G_FILE_TEST_IS_DIR))
			return create_app (plugin, id, g_app_info_get_display_name (G_APP_INFO (desktop)),
			                   NULL, GS_APP_STATE_INSTALLED);
		return NULL;
	}

	if (!json_parser_load_from_file (parser, manifest_path, NULL))
		return NULL;
	root = json_parser_get_root (parser);
	if (root == NULL || !JSON_NODE_HOLDS_OBJECT (root))
		return NULL;
	manifest = json_node_get_object (root);
	if (g_strcmp0 (manifest_string (manifest, "id"), id) != 0)
		return NULL;

	const gchar *name = manifest_string (manifest, "name");
	g_autofree gchar *launcher = g_build_filename (data_dir, "applications", desktop_id, NULL);
	g_autoptr(GDesktopAppInfo) desktop = g_desktop_app_info_new_from_filename (launcher);
	if ((name == NULL || g_str_equal (name, id)) && desktop != NULL)
		name = g_app_info_get_display_name (G_APP_INFO (desktop));
	return create_app (plugin, id, name != NULL ? name : id,
	                   manifest_string (manifest, "version"), GS_APP_STATE_INSTALLED);
}

static void
refine_async (GsPlugin *plugin, GsAppList *list, GsPluginRefineFlags flags,
#ifndef BND_GS_LEGACY_API
              GsPluginRefineRequireFlags require_flags,
#endif
              BND_GS_EVENT_PARAMETERS GCancellable *cancellable,
              GAsyncReadyCallback callback, gpointer user_data)
{
	g_autoptr(GTask) task = g_task_new (plugin, cancellable, callback, user_data);
	const guint length = gs_app_list_length (list);

	for (guint i = 0; i < length; i++) {
		GsApp *candidate = gs_app_list_index (list, i);
		g_autoptr(GsApp) installed = NULL;
		if (g_task_return_error_if_cancelled (task))
			return;
		if (!gs_app_has_quirk (candidate, GS_APP_QUIRK_IS_WILDCARD))
			continue;

		installed = installed_app_for_id (plugin, gs_app_get_id (candidate));
		if (installed != NULL &&
		    as_utils_data_id_match (gs_app_get_unique_id (candidate),
		                            gs_app_get_unique_id (installed), (AS_DATA_ID_MATCH_FLAG_LAST - 1)))
			gs_app_list_add (list, installed);
	}
	g_task_return_boolean (task, TRUE);
}

static void
list_apps_async (GsPlugin *plugin, GsAppQuery *query, GsPluginListAppsFlags flags,
                 BND_GS_EVENT_PARAMETERS
                 GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
	g_autoptr(GTask) task = g_task_new (plugin, cancellable, callback, user_data);
	g_autoptr(GsAppList) apps = gs_app_list_new ();
	const gchar * const *keywords = query != NULL ? gs_app_query_get_keywords (query) : NULL;
	const gboolean has_keywords = keywords != NULL && keywords[0] != NULL;
	const GsAppQueryTristate installed = query != NULL
		? gs_app_query_get_is_installed (query) : GS_APP_QUERY_TRISTATE_UNSET;

	if (g_task_return_error_if_cancelled (task))
		return;
	if (installed != GS_APP_QUERY_TRISTATE_FALSE && has_keywords && keywords[1] == NULL) {
		g_autoptr(GsApp) app = installed_app_for_id (plugin, keywords[0]);
		if (app != NULL) {
			gs_app_set_match_value (app, G_MAXUINT);
			gs_app_list_add (apps, app);
			g_task_return_pointer (task, g_steal_pointer (&apps), g_object_unref);
			return;
		}
	}
	if (installed != GS_APP_QUERY_TRISTATE_FALSE &&
	    (has_keywords || installed == GS_APP_QUERY_TRISTATE_TRUE)) {
		g_autofree gchar *dir_path = g_build_filename (g_get_user_data_dir (), "bnd", "apps", NULL);
		g_autoptr(GDir) dir = g_dir_open (dir_path, 0, NULL);
		const gchar *id;
		while (dir != NULL && (id = g_dir_read_name (dir)) != NULL) {
			if (g_task_return_error_if_cancelled (task))
				return;
			g_autofree gchar *desktop_id = g_strdup_printf ("bnd-%s.desktop", id);
			g_autoptr(GsApp) app = installed_app_for_id (plugin, desktop_id);
			if (app == NULL)
				continue;
			g_autofree gchar *name = g_utf8_casefold (gs_app_get_name (app), -1);
			gboolean matches = TRUE;
			for (guint i = 0; has_keywords && keywords[i] != NULL; i++) {
				g_autofree gchar *term = g_utf8_casefold (keywords[i], -1);
				if (strstr (desktop_id, term) == NULL && strstr (name, term) == NULL) {
					matches = FALSE;
					break;
				}
			}
			if (matches)
				gs_app_list_add (apps, app);
		}
	}
	g_task_return_pointer (task, g_steal_pointer (&apps), g_object_unref);
}

static void
inspect_done (GObject *object, GAsyncResult *result, gpointer user_data)
{
	g_autoptr(GTask) task = G_TASK (user_data);
	GsPlugin *plugin = g_task_get_source_object (task);
	GFile *file = g_task_get_task_data (task);
	g_autofree gchar *output = NULL;
	g_autoptr(GError) error = NULL;
	g_autoptr(JsonParser) parser = json_parser_new ();
	g_autoptr(GsApp) app = NULL;
	g_autoptr(GsAppList) apps = gs_app_list_new ();

	if (!finish_bnd (G_SUBPROCESS (object), result, &output, &error) ||
	    !json_parser_load_from_data (parser, output, -1, &error)) {
		g_task_return_error (task, g_steal_pointer (&error));
		return;
	}

	JsonNode *root = json_parser_get_root (parser);
	if (root == NULL || !JSON_NODE_HOLDS_OBJECT (root)) {
		g_task_return_new_error (task, GS_PLUGIN_ERROR, GS_PLUGIN_ERROR_INVALID_FORMAT,
		                         "Invalid BND manifest");
		return;
	}
	JsonObject *manifest = json_node_get_object (root);
	const gchar *id = manifest_string (manifest, "id");
	const gchar *name = manifest_string (manifest, "name");
	const gchar *version = manifest_string (manifest, "version");
	if (!valid_package_id (id) || version == NULL || *version == '\0') {
		g_task_return_new_error (task, GS_PLUGIN_ERROR, GS_PLUGIN_ERROR_INVALID_FORMAT,
		                         "Invalid BND package ID or version");
		return;
	}
	gboolean installed = json_object_get_boolean_member_with_default (manifest, "installed", FALSE);
	const gchar *installed_version = manifest_string (manifest, "installed_version");
	app = create_app (plugin, id, name != NULL && *name != '\0' ? name : id,
	                  installed && installed_version != NULL ? installed_version : version,
	                  installed ? GS_APP_STATE_INSTALLED : GS_APP_STATE_AVAILABLE_LOCAL);
	gs_app_set_metadata (app, "Bnd::ArchiveVersion", version);
	gs_app_set_local_file (app, file);
	gs_app_list_add (apps, app);
	g_task_return_pointer (task, g_steal_pointer (&apps), g_object_unref);
}

static void
file_to_app_async (GsPlugin *plugin, GFile *file, GsPluginFileToAppFlags flags,
                   BND_GS_EVENT_PARAMETERS
                   GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
	g_autoptr(GTask) task = g_task_new (plugin, cancellable, callback, user_data);
	g_autofree gchar *path = g_file_get_path (file);
	g_autoptr(GSubprocess) process = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *args[] = { "inspect", path, NULL };
	g_autofree gchar *lowercase_path = path != NULL ? g_ascii_strdown (path, -1) : NULL;

	if (lowercase_path == NULL || !g_str_has_suffix (lowercase_path, ".bnd")) {
		g_task_return_pointer (task, gs_app_list_new (), g_object_unref);
		return;
	}
	if (g_task_return_error_if_cancelled (task))
		return;

	process = start_bnd (args, &error);
	if (process == NULL) {
		g_task_return_error (task, g_steal_pointer (&error));
		return;
	}
	g_task_set_task_data (task, g_object_ref (file), g_object_unref);
	g_subprocess_communicate_utf8_async (process, NULL, cancellable, inspect_done,
	                                    g_steal_pointer (&task));
}

static GsAppList *
app_list_finish (GsPlugin *plugin, GAsyncResult *result, GError **error)
{
	return g_task_propagate_pointer (G_TASK (result), error);
}

typedef struct {
	GsAppList *apps;
	GsApp *current;
	guint next;
	gboolean remove;
} Operation;

static void
operation_free (gpointer data)
{
	Operation *operation = data;
	g_object_unref (operation->apps);
	g_free (operation);
}

static void process_next (GTask *task);

static void
operation_done (GObject *object, GAsyncResult *result, gpointer user_data)
{
	g_autoptr(GTask) task = G_TASK (user_data);
	Operation *operation = g_task_get_task_data (task);
	g_autoptr(GError) error = NULL;
	GsApp *app = operation->current;
	const gchar *version = gs_app_get_metadata_item (app, "Bnd::ArchiveVersion");

	if (!finish_bnd (G_SUBPROCESS (object), result, NULL, &error)) {
		gs_app_set_state_recover (app);
		g_task_return_error (task, g_steal_pointer (&error));
		return;
	}
	if (!operation->remove) {
		gs_app_set_version (app, version);
		set_app_icon (app, TRUE);
		gs_app_set_state (app, GS_APP_STATE_INSTALLED);
	} else if (gs_app_get_local_file (app) != NULL) {
		gs_app_set_version (app, version);
		set_app_icon (app, FALSE);
		gs_app_set_state (app, GS_APP_STATE_AVAILABLE_LOCAL);
	} else {
		gs_app_set_state (app, GS_APP_STATE_UNKNOWN);
	}
	gs_plugin_reload (g_task_get_source_object (task));
	process_next (task);
}

static void
process_next (GTask *task)
{
	GsPlugin *plugin = g_task_get_source_object (task);
	Operation *operation = g_task_get_task_data (task);

	while (operation->next < gs_app_list_length (operation->apps)) {
		GsApp *app = gs_app_list_index (operation->apps, operation->next++);
		g_autofree gchar *path = NULL;
		g_autoptr(GError) error = NULL;
		g_autoptr(GSubprocess) process = NULL;
		GFile *file;
		const gchar *id, *version;

		if (!gs_app_has_management_plugin (app, plugin))
			continue;
		if (g_task_return_error_if_cancelled (task))
			return;

		id = gs_app_get_metadata_item (app, "Bnd::PackageId");
		version = gs_app_get_metadata_item (app, "Bnd::ArchiveVersion");
		file = gs_app_get_local_file (app);
		path = file != NULL ? g_file_get_path (file) : NULL;
		if (!valid_package_id (id) || (!operation->remove && (path == NULL || version == NULL || *version == '\0'))) {
			g_task_return_new_error (task, GS_PLUGIN_ERROR, GS_PLUGIN_ERROR_INVALID_FORMAT,
			                         "Missing local BND package information");
			return;
		}

		const gchar *remove_args[] = { "remove", id, NULL };
		const gchar *install_args[] = { "install", "--gui", "--expected-id", id,
		                                "--expected-version", version, "--", path, NULL };
		process = start_bnd (operation->remove ? remove_args : install_args, &error);
		if (process == NULL) {
			g_task_return_error (task, g_steal_pointer (&error));
			return;
		}
		operation->current = app;
		gs_app_set_state (app, operation->remove ? GS_APP_STATE_REMOVING : GS_APP_STATE_INSTALLING);
		/* Once started, wait for the package transaction to reach its final state. */
		g_subprocess_communicate_utf8_async (process, NULL, NULL, operation_done, g_object_ref (task));
		return;
	}

	g_task_return_boolean (task, TRUE);
}

static void
operate_async (GsPlugin *plugin, GsAppList *apps, gboolean remove, gboolean skip,
               GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
	g_autoptr(GTask) task = g_task_new (plugin, cancellable, callback, user_data);
	Operation *operation;

	if (skip) {
		g_task_return_boolean (task, TRUE);
		return;
	}
	g_task_set_check_cancellable (task, FALSE);
	operation = g_new0 (Operation, 1);
	operation->apps = g_object_ref (apps);
	operation->remove = remove;
	g_task_set_task_data (task, operation, operation_free);
	process_next (task);
}

static void
install_async (GsPlugin *plugin, GsAppList *apps, GsPluginInstallAppsFlags flags,
               GsPluginProgressCallback progress, gpointer progress_data,
			   BND_GS_EVENT_PARAMETERS
               GsPluginAppNeedsUserActionCallback action, gpointer action_data,
               GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
	operate_async (plugin, apps, FALSE, (flags & GS_PLUGIN_INSTALL_APPS_FLAGS_NO_APPLY) != 0,
	               cancellable, callback, user_data);
}

static void
uninstall_async (GsPlugin *plugin, GsAppList *apps, GsPluginUninstallAppsFlags flags,
                 GsPluginProgressCallback progress, gpointer progress_data,
                 GsPluginEventCallback event, gpointer event_data,
                 GsPluginAppNeedsUserActionCallback action, gpointer action_data,
                 GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
	operate_async (plugin, apps, TRUE, FALSE, cancellable, callback, user_data);
}

static gboolean
operation_finish (GsPlugin *plugin, GAsyncResult *result, GError **error)
{
	return g_task_propagate_boolean (G_TASK (result), error);
}

static void
gs_plugin_bnd_init (GsPluginBnd *self)
{
}

static void
gs_plugin_bnd_class_init (GsPluginBndClass *klass)
{
	GsPluginClass *plugin_class = GS_PLUGIN_CLASS (klass);
	plugin_class->refine_async = refine_async;
	plugin_class->refine_finish = operation_finish;
	plugin_class->list_apps_async = list_apps_async;
	plugin_class->list_apps_finish = app_list_finish;
	plugin_class->file_to_app_async = file_to_app_async;
	plugin_class->file_to_app_finish = app_list_finish;
	plugin_class->install_apps_async = install_async;
	plugin_class->install_apps_finish = operation_finish;
	plugin_class->uninstall_apps_async = uninstall_async;
	plugin_class->uninstall_apps_finish = operation_finish;
	plugin_class->launch_async = gs_plugin_app_launch_async;
	plugin_class->launch_finish = gs_plugin_app_launch_finish;
}

G_MODULE_EXPORT GType
gs_plugin_query_type (void)
{
	return gs_plugin_bnd_get_type ();
}
