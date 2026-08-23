/*
 * calibmath — см. calibmath.h.
 *
 * Преобразование ищется методом наименьших квадратов: строится и решается
 * система из трёх уравнений с тремя неизвестными (отдельно для x и для y).
 * Три уравнения — потому что преобразование аффинное: растяжение, наклон
 * и сдвиг. Матрица маленькая, поэтому решается прямо, методом Гаусса
 * с выбором ведущего элемента.
 */
#include "calibmath.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void
calib_identity (CalibMatrix m)
{
	static const gdouble id[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

	memcpy (m, id, sizeof (id));
}

/* Решить систему 3×3. Возвращает FALSE, если матрица вырождена. */
static gboolean
solve3 (gdouble a[3][4], gdouble out[3])
{
	gint i, j, k;

	for (i = 0; i < 3; i++) {
		gint	best = i;
		gdouble max = fabs (a[i][i]);

		for (k = i + 1; k < 3; k++) {
			if (fabs (a[k][i]) > max) {
				max = fabs (a[k][i]);
				best = k;
			}
		}

		/* Ведущий элемент почти нулевой — точки лежат на одной прямой
		 * или совпадают, преобразование по ним не определить. */
		if (max < 1e-9)
			return FALSE;

		if (best != i) {
			for (j = 0; j < 4; j++) {
				gdouble t = a[i][j];

				a[i][j] = a[best][j];
				a[best][j] = t;
			}
		}

		for (k = i + 1; k < 3; k++) {
			gdouble f = a[k][i] / a[i][i];

			for (j = i; j < 4; j++)
				a[k][j] -= f * a[i][j];
		}
	}

	for (i = 2; i >= 0; i--) {
		gdouble sum = a[i][3];

		for (j = i + 1; j < 3; j++)
			sum -= a[i][j] * out[j];

		out[i] = sum / a[i][i];
	}

	return TRUE;
}

/* Нормальные уравнения для набора точек: ищем такие (p, q, r), что
 * target ≈ p*touch_x + q*touch_y + r. */
static gboolean
solve_axis (const CalibPoint *points, guint n, gboolean for_y, gdouble out[3])
{
	gdouble	a[3][4];
	guint	i, j;

	memset (a, 0, sizeof (a));

	for (i = 0; i < n; i++) {
		gdouble v[3];
		gdouble target;

		v[0] = points[i].touch_x;
		v[1] = points[i].touch_y;
		v[2] = 1.0;
		target = for_y ? points[i].target_y : points[i].target_x;

		for (j = 0; j < 3; j++) {
			guint k;

			for (k = 0; k < 3; k++)
				a[j][k] += v[j] * v[k];

			a[j][3] += v[j] * target;
		}
	}

	return solve3 (a, out);
}

gboolean
calib_solve (const CalibPoint *points, guint n_points,
	     const CalibMatrix current, CalibMatrix result)
{
	gdouble	 rx[3], ry[3];
	CalibMatrix corr;

	g_return_val_if_fail (points != NULL && result != NULL, FALSE);

	if (n_points < 3)
		return FALSE;

	if (!solve_axis (points, n_points, FALSE, rx)
	    || !solve_axis (points, n_points, TRUE, ry))
		return FALSE;

	/* Найденное преобразование исправляет то, что осталось после уже
	 * применённой матрицы, поэтому его нужно сложить с текущей —
	 * умножением матриц, а не заменой. Если во время замеров матрица
	 * была единичной, current и есть единичная, и произведение
	 * сводится к самой поправке. */
	corr[0] = rx[0]; corr[1] = rx[1]; corr[2] = rx[2];
	corr[3] = ry[0]; corr[4] = ry[1]; corr[5] = ry[2];
	corr[6] = 0.0;   corr[7] = 0.0;   corr[8] = 1.0;

	result[0] = corr[0] * current[0] + corr[1] * current[3];
	result[1] = corr[0] * current[1] + corr[1] * current[4];
	result[2] = corr[0] * current[2] + corr[1] * current[5] + corr[2];
	result[3] = corr[3] * current[0] + corr[4] * current[3];
	result[4] = corr[3] * current[1] + corr[4] * current[4];
	result[5] = corr[3] * current[2] + corr[4] * current[5] + corr[5];
	result[6] = 0.0;
	result[7] = 0.0;
	result[8] = 1.0;

	return TRUE;
}

gdouble
calib_residual (const CalibPoint *points, guint n_points, const CalibMatrix m)
{
	gdouble	worst = 0.0;
	guint	i;

	for (i = 0; i < n_points; i++) {
		gdouble x = m[0] * points[i].touch_x + m[1] * points[i].touch_y + m[2];
		gdouble y = m[3] * points[i].touch_x + m[4] * points[i].touch_y + m[5];
		gdouble d = hypot (x - points[i].target_x, y - points[i].target_y);

		if (d > worst)
			worst = d;
	}

	return worst;
}

gchar *
calib_to_string (const CalibMatrix m)
{
	GString	*out = g_string_new (NULL);
	gchar	 buf[G_ASCII_DTOSTR_BUF_SIZE];
	gint	 i;

	/* Только точка в качестве разделителя: при русской локали обычный
	 * printf написал бы «1,109179», и такую матрицу не примет ни XInput,
	 * ни наш собственный разбор при следующем запуске. */
	for (i = 0; i < 9; i++) {
		if (i > 0)
			g_string_append_c (out, ' ');
		g_string_append (out, g_ascii_formatd (buf, sizeof (buf), "%.6f", m[i]));
	}

	return g_string_free (out, FALSE);
}

gboolean
calib_from_string (const gchar *text, CalibMatrix m)
{
	gchar	**parts;
	gboolean  ok = TRUE;
	guint	  i;

	g_return_val_if_fail (text != NULL, FALSE);

	parts = g_strsplit_set (text, " ,\t\n", -1);

	for (i = 0; i < 9; i++) {
		guint k = 0, seen = 0;

		/* пропускаем пустые куски, которые даёт разделитель */
		for (k = 0; parts[k] != NULL; k++) {
			if (parts[k][0] == '\0')
				continue;
			if (seen == i)
				break;
			seen++;
		}

		if (parts[k] == NULL) {
			ok = FALSE;
			break;
		}

		m[i] = g_ascii_strtod (parts[k], NULL);
	}

	g_strfreev (parts);

	return ok;
}
