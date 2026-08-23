/*
 * Калибровка сенсорного экрана для Maemo Leste.
 *
 * Апплет панели настроек: показывает мишени, собирает касания, считает
 * поправку и применяет её к устройству ввода.
 *
 * Три вещи, которые определяют устройство этого кода.
 *
 * 1. На время замеров матрица калибровки сбрасывается в единичную. Иначе
 *    касания приходят уже исправленными старой матрицей, и калибровка
 *    считает саму себя. Прежнее значение запоминается и возвращается при
 *    отмене, ошибке и по предохранителю.
 *
 * 2. Окно создаётся вне управления менеджером окон (override-redirect):
 *    обычному окну Hildon отдаёт лишь рабочую зону 800×424 из 800×480,
 *    и углы экрана остались бы вне калибровки. Полноэкранный режим
 *    использовать нельзя — на этой системе он разваливается.
 *
 * 3. Ввод захватывается, поэтому предохранитель обязателен: если что-то
 *    пойдёт не так, через минуту с небольшим захват снимается сам,
 *    матрица возвращается, окно закрывается. Иначе устройство осталось бы
 *    без управления.
 */
#include <hildon-cp-plugin/hildon-cp-plugin-interface.h>
#include <hildon/hildon.h>
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <glib/gi18n-lib.h>
#include <math.h>

#include "calibmath.h"
#include "calibdev.h"
#include "calibstore.h"

/* Апплет живёт в процессе панели настроек, поэтому домен процесса
 * менять нельзя — обращаемся к своему по имени. */
#undef _
#define _(s)		dgettext (GETTEXT_PACKAGE, s)

#define N_TARGETS	5
#define TARGET_INSET	0.12		/* отступ мишеней от края, доли экрана */
#define SAFETY_MS	75000		/* предохранитель: снять захват и уйти */
#define MAX_RESIDUAL	0.05		/* хуже этого — просим повторить	*/

typedef struct {
	GtkWidget	*window;
	CalibDevice	*device;
	CalibMatrix	 saved;		/* матрица до калибровки	*/
	gboolean	 saved_valid;
	gboolean	 grabbed;

	CalibPoint	 points[N_TARGETS];
	guint		 current;

	GdkPixbuf	*target_icon;
	guint		 safety_id;
	gint		 width, height;

	gboolean	 finished_ok;
	gchar		*message;	/* что сказать пользователю после */
} Calib;

/* ------------------------------------------------------------------ */

static void
target_position (Calib *c, guint index, gdouble *x, gdouble *y)
{
	/* Четыре угла и центр — так же, как это делалось в Fremantle. */
	static const gdouble spots[N_TARGETS][2] = {
		{ 0.0, 0.0 }, { 1.0, 0.0 }, { 1.0, 1.0 }, { 0.0, 1.0 }, { 0.5, 0.5 }
	};
	gdouble sx = spots[index][0];
	gdouble sy = spots[index][1];

	*x = TARGET_INSET + sx * (1.0 - 2.0 * TARGET_INSET);
	*y = TARGET_INSET + sy * (1.0 - 2.0 * TARGET_INSET);
}

static gboolean
draw_cb (GtkWidget *widget, GdkEventExpose *event, gpointer data)
{
	Calib		*c = data;
	cairo_t		*cr;
	gdouble		 tx, ty;
	gchar		*text;
	PangoLayout	*layout;
	gint		 tw, th;

	cr = gdk_cairo_create (widget->window);

	/* Тёмный фон, светлая мишень: на неоткалиброванном экране важно,
	 * чтобы цель была видна безошибочно. */
	cairo_set_source_rgb (cr, 0, 0, 0);
	cairo_paint (cr);

	if (c->current < N_TARGETS) {
		target_position (c, c->current, &tx, &ty);
		tx *= c->width;
		ty *= c->height;

		if (c->target_icon != NULL) {
			gint iw = gdk_pixbuf_get_width (c->target_icon);
			gint ih = gdk_pixbuf_get_height (c->target_icon);

			gdk_cairo_set_source_pixbuf (cr, c->target_icon,
						     tx - iw / 2.0, ty - ih / 2.0);
			cairo_paint (cr);
		} else {
			/* запасная мишень, если штатной иконки нет */
			cairo_set_source_rgb (cr, 1, 1, 1);
			cairo_set_line_width (cr, 2.0);
			cairo_move_to (cr, tx - 15, ty);
			cairo_line_to (cr, tx + 15, ty);
			cairo_move_to (cr, tx, ty - 15);
			cairo_line_to (cr, tx, ty + 15);
			cairo_stroke (cr);
			cairo_arc (cr, tx, ty, 9, 0, 2 * G_PI);
			cairo_stroke (cr);
		}
	}

	if (c->current < N_TARGETS) {
		gchar *head = g_strdup_printf (_("Touch the centre of target %u"),
					       c->current + 1);

		text = g_strdup_printf ("%s\n\n%s", head, _("Press any key to cancel"));
		g_free (head);
	} else {
		text = g_strdup (_("Done"));
	}

	layout = pango_cairo_create_layout (cr);
	pango_layout_set_text (layout, text, -1);
	pango_layout_set_alignment (layout, PANGO_ALIGN_CENTER);
	pango_layout_get_pixel_size (layout, &tw, &th);

	cairo_set_source_rgb (cr, 1, 1, 1);
	cairo_move_to (cr, (c->width - tw) / 2.0, c->height * 0.62);
	pango_cairo_show_layout (cr, layout);

	g_object_unref (layout);
	g_free (text);
	cairo_destroy (cr);

	return TRUE;
}

/* ------------------------------------------------------------------ */

static void
release_input (Calib *c)
{
	if (!c->grabbed)
		return;

	gdk_pointer_ungrab (GDK_CURRENT_TIME);
	gdk_keyboard_ungrab (GDK_CURRENT_TIME);
	c->grabbed = FALSE;
}

static void
restore_matrix (Calib *c)
{
	if (c->device != NULL && c->saved_valid)
		calibdev_set_matrix (c->device, c->saved, NULL);
}

static void
finish (Calib *c, gboolean success, const gchar *message)
{
	if (c->safety_id != 0) {
		g_source_remove (c->safety_id);
		c->safety_id = 0;
	}

	release_input (c);

	c->finished_ok = success;
	g_free (c->message);
	c->message = g_strdup (message);

	if (!success)
		restore_matrix (c);

	gtk_main_quit ();
}

static gboolean
safety_cb (gpointer data)
{
	Calib *c = data;

	c->safety_id = 0;
	finish (c, FALSE, _("Calibration timed out, nothing was changed"));

	return FALSE;
}

/* Замеры и результат складываются в файл рядом с настройками: без них
 * неудачную калибровку не разобрать — на устройстве нет ни консоли под рукой,
 * ни возможности повторить тот же промах. */
static void
log_attempt (Calib *c, const CalibMatrix result, gboolean solved,
	     gdouble residual)
{
	GString	*text = g_string_new (NULL);
	gchar	*path, *dir, *m;
	guint	 i;

	g_string_append_printf (text, "# экран %dx%d, решение: %s\n",
				c->width, c->height, solved ? "есть" : "нет");

	if (c->saved_valid) {
		m = calib_to_string (c->saved);
		g_string_append_printf (text, "# матрица до калибровки: %s\n", m);
		g_free (m);
	}

	g_string_append (text, "# цель_x цель_y касание_x касание_y (доли экрана)\n");
	for (i = 0; i < N_TARGETS; i++)
	{
		gchar b1[G_ASCII_DTOSTR_BUF_SIZE], b2[G_ASCII_DTOSTR_BUF_SIZE];
		gchar b3[G_ASCII_DTOSTR_BUF_SIZE], b4[G_ASCII_DTOSTR_BUF_SIZE];

		g_string_append_printf (text, "%s %s %s %s\n",
			g_ascii_formatd (b1, sizeof (b1), "%.4f", c->points[i].target_x),
			g_ascii_formatd (b2, sizeof (b2), "%.4f", c->points[i].target_y),
			g_ascii_formatd (b3, sizeof (b3), "%.4f", c->points[i].touch_x),
			g_ascii_formatd (b4, sizeof (b4), "%.4f", c->points[i].touch_y));
	}

	if (solved) {
		m = calib_to_string (result);
		{
			gchar rb[G_ASCII_DTOSTR_BUF_SIZE];

			g_string_append_printf (text, "# найдено: %s\n# разброс: %s\n",
				m, g_ascii_formatd (rb, sizeof (rb), "%.4f", residual));
		}
		g_free (m);
	}

	path = g_build_filename (g_get_user_config_dir (),
				 "screen-calibration.log", NULL);
	dir = g_path_get_dirname (path);
	g_mkdir_with_parents (dir, 0755);
	g_file_set_contents (path, text->str, -1, NULL);

	g_free (dir);
	g_free (path);
	g_string_free (text, TRUE);
}

static void
apply_result (Calib *c)
{
	CalibMatrix	 result;
	CalibMatrix	 identity;
	GError		*error = NULL;
	gdouble		 residual;
	gchar		*text;

	/* Замеры сняты при единичной матрице, поэтому найденная поправка
	 * и есть искомая матрица. Складывать её со старой нельзя: та тоже
	 * переворачивает ось Y, и переворот применился бы дважды. */
	calib_identity (identity);

	if (!calib_solve (c->points, N_TARGETS, identity, result)) {
		log_attempt (c, result, FALSE, 0.0);
		finish (c, FALSE, _("Calibration failed. Please try again."));
		return;
	}

	residual = calib_residual (c->points, N_TARGETS, result);
	log_attempt (c, result, TRUE, residual);

	if (residual > MAX_RESIDUAL) {
		gchar *text = g_strdup_printf (
			_("Touches were %.0f%% off. Please try again."),
			residual * 100.0);

		finish (c, FALSE, text);
		g_free (text);
		return;
	}

	if (!calibdev_set_matrix (c->device, result, &error)) {
		text = g_strdup_printf (_("Could not apply: %s"),
					error ? error->message : "?");
		finish (c, FALSE, text);
		g_free (text);
		g_clear_error (&error);
		return;
	}

	if (!calibstore_save (result, &error)) {
		/* Матрица уже применена, потеряется только после перезагрузки —
		 * об этом честно говорим, но калибровку не отменяем. */
		text = g_strdup_printf (_("Calibrated, but could not save: %s"),
					error ? error->message : "?");
		finish (c, TRUE, text);
		g_free (text);
		g_clear_error (&error);
		return;
	}

	finish (c, TRUE, _("Screen calibration complete"));
}

static gboolean
button_cb (GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	Calib	*c = data;
	gdouble	 tx, ty;

	if (c->current >= N_TARGETS)
		return TRUE;

	target_position (c, c->current, &tx, &ty);

	/* Насколько далеко пришлось касание — здесь не проверяем: пока
	 * матрица единичная, промах может быть во весь экран, и это нормально.
	 * Годность замеров оценивается в конце, по невязке решения. */
	c->points[c->current].target_x = tx;
	c->points[c->current].target_y = ty;
	c->points[c->current].touch_x  = event->x / (gdouble) c->width;
	c->points[c->current].touch_y  = event->y / (gdouble) c->height;

	c->current++;

	if (c->current >= N_TARGETS)
		apply_result (c);
	else
		gtk_widget_queue_draw (widget);

	return TRUE;
}

/* Отменять по Escape нельзя: на клавиатуре N900 такой клавиши попросту нет.
 * Поэтому годится любая клавиша — во время калибровки клавиатура не нужна,
 * а пользователю не приходится гадать, какая именно сработает. Модификаторы
 * пропускаем, чтобы случайный Shift не обрывал работу. */
static gboolean
key_cb (GtkWidget *widget, GdkEventKey *event, gpointer data)
{
	Calib *c = data;

	switch (event->keyval) {
	case GDK_Shift_L:  case GDK_Shift_R:
	case GDK_Control_L: case GDK_Control_R:
	case GDK_Alt_L:    case GDK_Alt_R:
	case GDK_ISO_Level3_Shift:
	case GDK_Caps_Lock:
		return TRUE;
	default:
		finish (c, FALSE, NULL);
		return TRUE;
	}
}

/* ------------------------------------------------------------------ */

static gboolean
start_calibration (Calib *c, GError **error)
{
	GdkScreen	*screen = gdk_screen_get_default ();
	GdkWindow	*gdk_window;
	CalibMatrix	 identity;
	GtkIconTheme	*theme;

	c->device = calibdev_open (error);
	if (c->device == NULL)
		return FALSE;

	c->saved_valid = calibdev_get_matrix (c->device, c->saved);

	c->width = gdk_screen_get_width (screen);
	c->height = gdk_screen_get_height (screen);

	theme = gtk_icon_theme_get_default ();
	c->target_icon = gtk_icon_theme_load_icon (theme, "control_calibration_target",
						   32, 0, NULL);

	c->window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
	gtk_widget_set_app_paintable (c->window, TRUE);
	gtk_widget_set_size_request (c->window, c->width, c->height);
	gtk_widget_add_events (c->window, GDK_BUTTON_PRESS_MASK | GDK_KEY_PRESS_MASK);
	g_signal_connect (c->window, "expose-event", G_CALLBACK (draw_cb), c);
	g_signal_connect (c->window, "button-press-event", G_CALLBACK (button_cb), c);
	g_signal_connect (c->window, "key-press-event", G_CALLBACK (key_cb), c);

	gtk_widget_realize (c->window);
	gdk_window = c->window->window;

	/* Окно вне управления менеджером: только так достаются углы экрана. */
	gdk_window_set_override_redirect (gdk_window, TRUE);
	gdk_window_move_resize (gdk_window, 0, 0, c->width, c->height);

	gtk_widget_show (c->window);
	gdk_window_raise (gdk_window);

	if (gdk_pointer_grab (gdk_window, TRUE,
			      GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK,
			      NULL, NULL, GDK_CURRENT_TIME) == GDK_GRAB_SUCCESS
	    && gdk_keyboard_grab (gdk_window, TRUE, GDK_CURRENT_TIME) == GDK_GRAB_SUCCESS)
		c->grabbed = TRUE;

	/* Только теперь снимаем поправку: дальше касания приходят «как есть». */
	calib_identity (identity);
	if (!calibdev_set_matrix (c->device, identity, error)) {
		release_input (c);
		return FALSE;
	}

	c->safety_id = g_timeout_add (SAFETY_MS, safety_cb, c);

	return TRUE;
}

/* Точка входа апплета панели настроек. */
osso_return_t
execute (osso_context_t *osso, gpointer data, gboolean user_activated)
{
	Calib	 c;
	GError	*error = NULL;

	memset (&c, 0, sizeof (c));

	bindtextdomain (GETTEXT_PACKAGE, LOCALEDIR);
	bind_textdomain_codeset (GETTEXT_PACKAGE, "UTF-8");

	if (!start_calibration (&c, &error)) {
		gchar *msg = g_strdup_printf (_("Cannot calibrate: %s"),
					      error ? error->message : "?");

		hildon_banner_show_information (GTK_WIDGET (data), NULL, msg);
		g_free (msg);
		g_clear_error (&error);
		calibdev_free (c.device);

		return OSSO_ERROR;
	}

	gtk_main ();

	if (c.window != NULL)
		gtk_widget_destroy (c.window);
	if (c.target_icon != NULL)
		g_object_unref (c.target_icon);

	if (c.message != NULL)
		hildon_banner_show_information (GTK_WIDGET (data), NULL, c.message);

	g_free (c.message);
	calibdev_free (c.device);

	return c.finished_ok ? OSSO_OK : OSSO_ERROR;
}

osso_return_t
save_state (osso_context_t *osso, gpointer data)
{
	return OSSO_OK;
}
