// SPDX-License-Identifier: GPL-2.0

#include <linux/export.h>
#include <linux/module.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>
#include <linux/plist.h>
#include <linux/spinlock.h>
#include <soc/samsung/exynos_pm_qos.h>

enum exynos_pm_qos_type {
	EXYNOS_PM_QOS_MAX,
	EXYNOS_PM_QOS_MIN,
};

struct exynos_pm_qos_constraints {
	struct plist_head list;
	s32 target_value;
	s32 default_value;
	enum exynos_pm_qos_type type;
	struct blocking_notifier_head notifiers;
};

struct exynos_pm_qos_object {
	struct exynos_pm_qos_constraints constraints;
	const char *name;
};

static DEFINE_SPINLOCK(exynos_pm_qos_lock);

#define QOS_MIN_OBJ(cls, def, nm) \
	[cls] = { \
		.constraints = { \
			.list = PLIST_HEAD_INIT(exynos_pm_qos_objs[cls].constraints.list), \
			.target_value = def, \
			.default_value = def, \
			.type = EXYNOS_PM_QOS_MAX, \
			.notifiers = BLOCKING_NOTIFIER_INIT(exynos_pm_qos_objs[cls].constraints.notifiers), \
		}, \
		.name = nm, \
	}

#define QOS_MAX_OBJ(cls, def, nm) \
	[cls] = { \
		.constraints = { \
			.list = PLIST_HEAD_INIT(exynos_pm_qos_objs[cls].constraints.list), \
			.target_value = def, \
			.default_value = def, \
			.type = EXYNOS_PM_QOS_MIN, \
			.notifiers = BLOCKING_NOTIFIER_INIT(exynos_pm_qos_objs[cls].constraints.notifiers), \
		}, \
		.name = nm, \
	}

static struct exynos_pm_qos_object exynos_pm_qos_objs[EXYNOS_PM_QOS_NUM_CLASSES] = {
	QOS_MIN_OBJ(PM_QOS_DEVICE_THROUGHPUT, 0, "device_throughput"),
	QOS_MAX_OBJ(PM_QOS_DEVICE_THROUGHPUT_MAX, INT_MAX, "device_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_INTCAM_THROUGHPUT, 0, "intcam_throughput"),
	QOS_MAX_OBJ(PM_QOS_INTCAM_THROUGHPUT_MAX, INT_MAX, "intcam_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_BUS_THROUGHPUT, 0, "bus_throughput"),
	QOS_MAX_OBJ(PM_QOS_BUS_THROUGHPUT_MAX, INT_MAX, "bus_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_DISPLAY_THROUGHPUT, 0, "display_throughput"),
	QOS_MAX_OBJ(PM_QOS_DISPLAY_THROUGHPUT_MAX, INT_MAX, "display_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_CAM_THROUGHPUT, 0, "cam_throughput"),
	QOS_MAX_OBJ(PM_QOS_CAM_THROUGHPUT_MAX, INT_MAX, "cam_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_AUD_THROUGHPUT, 0, "aud_throughput"),
	QOS_MAX_OBJ(PM_QOS_AUD_THROUGHPUT_MAX, INT_MAX, "aud_throughput_max"),
	QOS_MIN_OBJ(PM_QOS_MFC_THROUGHPUT, 0, "mfc_throughput"),
	QOS_MAX_OBJ(PM_QOS_MFC_THROUGHPUT_MAX, INT_MAX, "mfc_throughput_max"),
};

static s32 exynos_pm_qos_compute(struct exynos_pm_qos_constraints *c)
{
	if (plist_head_empty(&c->list))
		return c->default_value;

	if (c->type == EXYNOS_PM_QOS_MAX)
		return plist_last(&c->list)->prio;

	return plist_first(&c->list)->prio;
}

static void exynos_pm_qos_apply(struct exynos_pm_qos_request *req,
				  s32 value, bool remove)
{
	struct exynos_pm_qos_constraints *c;
	unsigned long flags;
	s32 prev, curr;
	int cls;

	if (!req || req->pm_qos_class <= EXYNOS_PM_QOS_RESERVED ||
	    req->pm_qos_class >= EXYNOS_PM_QOS_NUM_CLASSES)
		return;

	cls = req->pm_qos_class;
	c = &exynos_pm_qos_objs[cls].constraints;

	spin_lock_irqsave(&exynos_pm_qos_lock, flags);
	prev = c->target_value;
	if (!plist_node_empty(&req->node))
		plist_del(&req->node, &c->list);

	if (!remove) {
		if (value == PM_QOS_DEFAULT_VALUE)
			value = c->default_value;
		plist_node_init(&req->node, value);
		plist_add(&req->node, &c->list);
	}

	curr = exynos_pm_qos_compute(c);
	c->target_value = curr;
	spin_unlock_irqrestore(&exynos_pm_qos_lock, flags);

	if (prev != curr)
		blocking_notifier_call_chain(&c->notifiers, curr, NULL);
}

static void exynos_pm_qos_work_fn(struct work_struct *work)
{
	struct exynos_pm_qos_request *req =
		container_of(to_delayed_work(work),
			     struct exynos_pm_qos_request, work);

	exynos_pm_qos_update_request(req, PM_QOS_DEFAULT_VALUE);
}

int exynos_pm_qos_request_active(struct exynos_pm_qos_request *req)
{
	return req && req->pm_qos_class != EXYNOS_PM_QOS_RESERVED;
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_request_active);

void exynos_pm_qos_add_request(struct exynos_pm_qos_request *req,
			       int pm_qos_class, s32 value)
{
	if (!req || exynos_pm_qos_request_active(req))
		return;

	req->pm_qos_class = pm_qos_class;
	plist_node_init(&req->node, 0);
	INIT_DELAYED_WORK(&req->work, exynos_pm_qos_work_fn);
	exynos_pm_qos_apply(req, value, false);
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_add_request);

void exynos_pm_qos_update_request(struct exynos_pm_qos_request *req,
				  s32 new_value)
{
	if (!exynos_pm_qos_request_active(req))
		return;

	cancel_delayed_work_sync(&req->work);
	exynos_pm_qos_apply(req, new_value, false);
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_update_request);

void exynos_pm_qos_update_request_timeout(struct exynos_pm_qos_request *req,
					  s32 new_value,
					  unsigned long timeout_us)
{
	if (!exynos_pm_qos_request_active(req))
		return;

	cancel_delayed_work_sync(&req->work);
	exynos_pm_qos_apply(req, new_value, false);
	schedule_delayed_work(&req->work, usecs_to_jiffies(timeout_us));
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_update_request_timeout);

void exynos_pm_qos_remove_request(struct exynos_pm_qos_request *req)
{
	if (!exynos_pm_qos_request_active(req))
		return;

	cancel_delayed_work_sync(&req->work);
	exynos_pm_qos_apply(req, 0, true);
	req->pm_qos_class = EXYNOS_PM_QOS_RESERVED;
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_remove_request);

int exynos_pm_qos_request(int pm_qos_class)
{
	if (pm_qos_class <= EXYNOS_PM_QOS_RESERVED ||
	    pm_qos_class >= EXYNOS_PM_QOS_NUM_CLASSES)
		return 0;

	return READ_ONCE(exynos_pm_qos_objs[pm_qos_class].constraints.target_value);
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_request);

int exynos_pm_qos_add_notifier(int pm_qos_class, struct notifier_block *nb)
{
	if (pm_qos_class <= EXYNOS_PM_QOS_RESERVED ||
	    pm_qos_class >= EXYNOS_PM_QOS_NUM_CLASSES)
		return -EINVAL;

	return blocking_notifier_chain_register(
		&exynos_pm_qos_objs[pm_qos_class].constraints.notifiers, nb);
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_add_notifier);

int exynos_pm_qos_remove_notifier(int pm_qos_class, struct notifier_block *nb)
{
	if (pm_qos_class <= EXYNOS_PM_QOS_RESERVED ||
	    pm_qos_class >= EXYNOS_PM_QOS_NUM_CLASSES)
		return -EINVAL;

	return blocking_notifier_chain_unregister(
		&exynos_pm_qos_objs[pm_qos_class].constraints.notifiers, nb);
}
EXPORT_SYMBOL_GPL(exynos_pm_qos_remove_notifier);
MODULE_LICENSE("GPL");
