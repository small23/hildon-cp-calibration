/*
 * calibdev — чтение и запись матрицы калибровки сенсорного экрана
 * через свойства XInput.
 *
 * На Maemo Leste матрицу применяет libinput: свойство «libinput Calibration
 * Matrix» у устройства ввода. Права root для записи не нужны — достаточно
 * быть владельцем сессии.
 */
#ifndef CALIBDEV_H
#define CALIBDEV_H

#include <glib.h>
#include "calibmath.h"

typedef struct _CalibDevice CalibDevice;

/* Найти сенсорный экран: устройство с матрицей калибровки. Возвращает NULL,
 * если такого нет (например, у машины только мышь). */
CalibDevice	*calibdev_open		(GError **error);
void		 calibdev_free		(CalibDevice *dev);

const gchar	*calibdev_get_name	(CalibDevice *dev);

gboolean	 calibdev_get_matrix	(CalibDevice *dev, CalibMatrix m);
gboolean	 calibdev_set_matrix	(CalibDevice *dev, const CalibMatrix m,
					 GError **error);
/* Матрица, с которой устройство пришло из системы: к ней возвращаемся
 * по кнопке «Сбросить». */
gboolean	 calibdev_get_default	(CalibDevice *dev, CalibMatrix m);

#endif /* CALIBDEV_H */
