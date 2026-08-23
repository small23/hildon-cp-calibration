/*
 * calibstore — см. calibstore.h.
 */
#include "calibstore.h"

#include <glib/gstdio.h>
#include <gio/gio.h>

#define STORE_NAME	"screen-calibration"

gchar *
calibstore_path (void)
{
	return g_build_filename (g_get_user_config_dir (), STORE_NAME, NULL);
}

gboolean
calibstore_save (const CalibMatrix m, GError **error)
{
	gchar	*path = calibstore_path ();
	gchar	*dir = g_path_get_dirname (path);
	gchar	*text;
	gchar	*contents;
	gboolean ok;

	g_mkdir_with_parents (dir, 0755);

	text = calib_to_string (m);
	contents = g_strdup_printf (
		"# Матрица калибровки сенсорного экрана.\n"
		"# Записана апплетом «Калибровка экрана»; применяется при входе\n"
		"# в сессию скриптом /etc/X11/Xsession.d/60screen-calibration.\n"
		"# Девять чисел — строки матрицы 3×3 для libinput.\n"
		"%s\n", text);

	ok = g_file_set_contents (path, contents, -1, error);

	g_free (contents);
	g_free (text);
	g_free (dir);
	g_free (path);

	return ok;
}

gboolean
calibstore_load (CalibMatrix m, GError **error)
{
	gchar	 *path = calibstore_path ();
	gchar	 *contents = NULL;
	gboolean  ok = FALSE;

	if (g_file_get_contents (path, &contents, NULL, error)) {
		gchar **lines = g_strsplit (contents, "\n", -1);
		guint	i;

		for (i = 0; lines[i] != NULL; i++) {
			gchar *line = g_strstrip (lines[i]);

			if (*line == '\0' || *line == '#')
				continue;

			ok = calib_from_string (line, m);
			break;
		}

		if (!ok)
			g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
				     "в файле нет матрицы");

		g_strfreev (lines);
	}

	g_free (contents);
	g_free (path);

	return ok;
}
