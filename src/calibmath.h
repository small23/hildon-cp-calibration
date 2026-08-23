/*
 * calibmath — расчёт матрицы калибровки сенсорного экрана.
 *
 * Задача: зная, куда пользователь целился и куда на самом деле пришло
 * касание, найти преобразование, которое исправляет разницу.
 *
 * Работаем в долях экрана (0..1), потому что именно так задаётся
 * «libinput Calibration Matrix»: она преобразует нормализованные
 * координаты устройства в нормализованные экранные.
 */
#ifndef CALIBMATH_H
#define CALIBMATH_H

#include <glib.h>

typedef struct {
	gdouble target_x, target_y;	/* куда целились, доли экрана	*/
	gdouble touch_x,  touch_y;	/* куда пришло касание		*/
} CalibPoint;

/* Матрица 3×3 в порядке, который понимает libinput:
 * x' = m[0]*x + m[1]*y + m[2]
 * y' = m[3]*x + m[4]*y + m[5]
 * последняя строка всегда 0 0 1.
 */
typedef gdouble CalibMatrix[9];

/* Найти преобразование по набору точек методом наименьших квадратов.
 * Точек нужно не меньше трёх; при вырожденном наборе (например, все
 * касания в одном месте) возвращает FALSE и матрицу не трогает. */
gboolean calib_solve (const CalibPoint *points, guint n_points,
		      const CalibMatrix current, CalibMatrix result);

/* Насколько промахнулся пользователь: наибольшее отклонение точки
 * от предсказания, в долях экрана. Позволяет отсеять негодную попытку. */
gdouble  calib_residual (const CalibPoint *points, guint n_points,
			 const CalibMatrix m);

void	 calib_identity (CalibMatrix m);
gchar	*calib_to_string (const CalibMatrix m);	/* девять чисел через пробел */
gboolean calib_from_string (const gchar *text, CalibMatrix m);

#endif /* CALIBMATH_H */
