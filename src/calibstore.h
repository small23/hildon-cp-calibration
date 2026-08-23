/*
 * calibstore — где живёт результат калибровки.
 *
 * Системная матрица задана udev-правилом пакета leste-config-n900, одна
 * на все устройства. Править её нельзя по двум причинам: нужны права root
 * и при обновлении пакета правка потеряется. Поэтому свой результат
 * складывается в домашний каталог, а применяется при входе в сессию
 * скриптом из /etc/X11/Xsession.d — так пользовательская калибровка
 * переживает и перезагрузку, и обновление системных пакетов.
 */
#ifndef CALIBSTORE_H
#define CALIBSTORE_H

#include <glib.h>
#include "calibmath.h"

/* ~/.config/screen-calibration */
gchar	*calibstore_path  (void);
gboolean calibstore_save  (const CalibMatrix m, GError **error);
gboolean calibstore_load  (CalibMatrix m, GError **error);

#endif /* CALIBSTORE_H */
