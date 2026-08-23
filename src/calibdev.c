/*
 * calibdev — см. calibdev.h.
 */
#include "calibdev.h"

#include <gio/gio.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/XInput2.h>
#include <gdk/gdkx.h>
#include <string.h>

#define PROP_MATRIX	"libinput Calibration Matrix"
#define PROP_DEFAULT	"libinput Calibration Matrix Default"

struct _CalibDevice {
	Display	*dpy;
	int	 device_id;
	gchar	*name;
	Atom	 atom_matrix;
	Atom	 atom_default;
	Atom	 atom_float;
};

static gboolean
device_has_property (Display *dpy, int id, Atom prop)
{
	Atom		*props;
	int		 n, i;
	gboolean	 found = FALSE;

	props = XIListProperties (dpy, id, &n);
	if (props == NULL)
		return FALSE;

	for (i = 0; i < n; i++) {
		if (props[i] == prop) {
			found = TRUE;
			break;
		}
	}

	XFree (props);

	return found;
}

CalibDevice *
calibdev_open (GError **error)
{
	Display		*dpy = GDK_DISPLAY_XDISPLAY (gdk_display_get_default ());
	CalibDevice	*dev;
	XIDeviceInfo	*info;
	int		 n_devices, i;
	Atom		 atom_matrix;

	atom_matrix = XInternAtom (dpy, PROP_MATRIX, True);
	if (atom_matrix == None) {
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
			     "в системе нет устройств с матрицей калибровки");
		return NULL;
	}

	info = XIQueryDevice (dpy, XIAllDevices, &n_devices);
	if (info == NULL) {
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED,
			     "не удалось получить список устройств ввода");
		return NULL;
	}

	dev = NULL;

	for (i = 0; i < n_devices; i++) {
		if (info[i].use != XISlavePointer && info[i].use != XIFloatingSlave)
			continue;
		if (!info[i].enabled)
			continue;
		if (!device_has_property (dpy, info[i].deviceid, atom_matrix))
			continue;

		dev = g_slice_new0 (CalibDevice);
		dev->dpy = dpy;
		dev->device_id = info[i].deviceid;
		dev->name = g_strdup (info[i].name);
		dev->atom_matrix = atom_matrix;
		dev->atom_default = XInternAtom (dpy, PROP_DEFAULT, True);
		dev->atom_float = XInternAtom (dpy, "FLOAT", True);
		break;
	}

	XIFreeDeviceInfo (info);

	if (dev == NULL)
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
			     "сенсорный экран не найден");
	else if (dev->atom_float == None) {
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
			     "X-сервер не знает вещественных свойств");
		calibdev_free (dev);
		dev = NULL;
	}

	return dev;
}

void
calibdev_free (CalibDevice *dev)
{
	if (dev == NULL)
		return;

	g_free (dev->name);
	g_slice_free (CalibDevice, dev);
}

const gchar *
calibdev_get_name (CalibDevice *dev)
{
	return (dev != NULL) ? dev->name : NULL;
}

static gboolean
read_matrix (CalibDevice *dev, Atom prop, CalibMatrix m)
{
	Atom		 type;
	int		 format;
	unsigned long	 n_items, bytes_after;
	unsigned char	*data = NULL;
	gint		 i;

	if (prop == None)
		return FALSE;

	if (XIGetProperty (dev->dpy, dev->device_id, prop, 0, 9, False,
			   dev->atom_float, &type, &format, &n_items,
			   &bytes_after, &data) != Success)
		return FALSE;

	if (data == NULL || type != dev->atom_float || format != 32 || n_items != 9) {
		if (data != NULL)
			XFree (data);
		return FALSE;
	}

	/* Свойство хранится как float, а не double: сначала читаем как float. */
	for (i = 0; i < 9; i++)
		m[i] = ((float *) data)[i];

	XFree (data);

	return TRUE;
}

gboolean
calibdev_get_matrix (CalibDevice *dev, CalibMatrix m)
{
	g_return_val_if_fail (dev != NULL, FALSE);

	return read_matrix (dev, dev->atom_matrix, m);
}

gboolean
calibdev_get_default (CalibDevice *dev, CalibMatrix m)
{
	g_return_val_if_fail (dev != NULL, FALSE);

	return read_matrix (dev, dev->atom_default, m);
}

gboolean
calibdev_set_matrix (CalibDevice *dev, const CalibMatrix m, GError **error)
{
	float	values[9];
	gint	i;

	g_return_val_if_fail (dev != NULL, FALSE);

	for (i = 0; i < 9; i++)
		values[i] = (float) m[i];

	gdk_error_trap_push ();

	XIChangeProperty (dev->dpy, dev->device_id, dev->atom_matrix,
			  dev->atom_float, 32, XIPropModeReplace,
			  (unsigned char *) values, 9);
	XSync (dev->dpy, False);

	if (gdk_error_trap_pop () != 0) {
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED,
			     "X-сервер отклонил новую матрицу");
		return FALSE;
	}

	return TRUE;
}
