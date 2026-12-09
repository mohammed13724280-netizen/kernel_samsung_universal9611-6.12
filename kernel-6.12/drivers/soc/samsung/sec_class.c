// SPDX-License-Identifier: GPL-2.0
#include <linux/device.h>
#include <linux/err.h>
#include <linux/export.h>
#include <linux/mutex.h>
#include <linux/sec_class.h>

struct class *sec_class;
EXPORT_SYMBOL_GPL(sec_class);

static DEFINE_MUTEX(sec_class_lock);
static atomic_t sec_dev_minor = ATOMIC_INIT(0);

static int sec_class_init_once(void)
{
	mutex_lock(&sec_class_lock);
	if (!sec_class) {
		struct class *cls = class_create("sec");

		if (IS_ERR(cls)) {
			mutex_unlock(&sec_class_lock);
			return PTR_ERR(cls);
		}
		sec_class = cls;
	}
	mutex_unlock(&sec_class_lock);
	return 0;
}

struct device *sec_device_create(void *drvdata, const char *fmt)
{
	int ret;

	ret = sec_class_init_once();
	if (ret)
		return ERR_PTR(ret);

	return device_create(sec_class, NULL,
			     MKDEV(0, atomic_inc_return(&sec_dev_minor)),
			     drvdata, "%s", fmt);
}
EXPORT_SYMBOL_GPL(sec_device_create);

void sec_device_destroy(dev_t devt)
{
	if (sec_class)
		device_destroy(sec_class, devt);
}
EXPORT_SYMBOL_GPL(sec_device_destroy);
