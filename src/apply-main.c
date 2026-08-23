/*
 * screen-calibration-apply — применяет сохранённую калибровку.
 *
 * Запускается при входе в сессию из /etc/X11/Xsession.d. Если файла нет,
 * молча выходит: значит пользователь экран не калибровал и должна
 * действовать системная матрица.
 */
#include <gtk/gtk.h>
#include <stdio.h>

#include "calibmath.h"
#include "calibdev.h"
#include "calibstore.h"

int
main (int argc, char **argv)
{
	CalibMatrix	 m;
	CalibDevice	*dev;
	GError		*error = NULL;
	gchar		*path;

	gtk_init (&argc, &argv);

	path = calibstore_path ();
	if (!g_file_test (path, G_FILE_TEST_EXISTS)) {
		g_free (path);
		return 0;
	}
	g_free (path);

	if (!calibstore_load (m, &error)) {
		g_printerr ("калибровка не прочитана: %s\n", error->message);
		g_clear_error (&error);
		return 1;
	}

	dev = calibdev_open (&error);
	if (dev == NULL) {
		g_printerr ("сенсорный экран не найден: %s\n", error->message);
		g_clear_error (&error);
		return 1;
	}

	if (!calibdev_set_matrix (dev, m, &error)) {
		g_printerr ("матрица не применена: %s\n", error->message);
		g_clear_error (&error);
		calibdev_free (dev);
		return 1;
	}

	calibdev_free (dev);

	return 0;
}
