/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_SEC_CLASS_H
#define _LINUX_SEC_CLASS_H

#include <linux/device.h>

extern struct class *sec_class;

struct device *sec_device_create(void *drvdata, const char *fmt);
void sec_device_destroy(dev_t devt);

#endif /* _LINUX_SEC_CLASS_H */
