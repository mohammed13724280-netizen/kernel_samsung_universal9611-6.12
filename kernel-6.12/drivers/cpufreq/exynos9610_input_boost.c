// SPDX-License-Identifier: GPL-2.0

#include <linux/cpufreq.h>
#include <linux/input.h>
#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/pm_qos.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <soc/samsung/exynos_pm_qos.h>

static bool enabled = true;
module_param(enabled, bool, 0644);

static unsigned int duration_ms = 130;
module_param(duration_ms, uint, 0644);

static unsigned int tail_duration_ms = 250;
module_param(tail_duration_ms, uint, 0644);

static unsigned int little_boost_khz = 806000;
module_param(little_boost_khz, uint, 0644);

static unsigned int big_boost_khz = 1144000;
module_param(big_boost_khz, uint, 0644);

static unsigned int mif_boost_khz = 1014000;
module_param(mif_boost_khz, uint, 0644);

static struct freq_qos_request little_req;
static struct freq_qos_request big_req;
static struct exynos_pm_qos_request mif_req;
static struct workqueue_struct *ib_wq;
static bool little_ready;
static bool big_ready;
static bool boost_active;
static bool boost_in_tail;
static unsigned long last_boost_jiffies;

static void input_boost_init_cpu(unsigned int cpu, struct freq_qos_request *req,
				 bool *ready)
{
	struct cpufreq_policy *policy;

	if (*ready)
		return;

	policy = cpufreq_cpu_get(cpu);
	if (!policy)
		return;

	if (freq_qos_add_request(&policy->constraints, req, FREQ_QOS_MIN, 0) >= 0)
		*ready = true;

	cpufreq_cpu_put(policy);
}

static void input_boost_on_fn(struct work_struct *work)
{
	if (!enabled)
		return;

	input_boost_init_cpu(0, &little_req, &little_ready);
	input_boost_init_cpu(4, &big_req, &big_ready);

	if (little_ready && little_boost_khz)
		freq_qos_update_request(&little_req, little_boost_khz);
	if (big_ready && big_boost_khz)
		freq_qos_update_request(&big_req, big_boost_khz);

	if (!exynos_pm_qos_request_active(&mif_req))
		exynos_pm_qos_add_request(&mif_req, PM_QOS_BUS_THROUGHPUT, 0);
	if (mif_boost_khz)
		exynos_pm_qos_update_request(&mif_req, mif_boost_khz);

	WRITE_ONCE(boost_in_tail, false);
	WRITE_ONCE(boost_active, true);
}

static void input_boost_tail_fn(struct work_struct *work)
{
	if (!READ_ONCE(boost_active))
		return;

	if (big_ready && big_boost_khz)
		freq_qos_update_request(&big_req, min(big_boost_khz, 936000U));
	WRITE_ONCE(boost_in_tail, true);
}

static void input_boost_off_fn(struct work_struct *work)
{
	if (!READ_ONCE(boost_active))
		return;

	if (little_ready)
		freq_qos_update_request(&little_req, 0);
	if (big_ready)
		freq_qos_update_request(&big_req, 0);
	if (exynos_pm_qos_request_active(&mif_req))
		exynos_pm_qos_update_request(&mif_req, 0);

	WRITE_ONCE(boost_in_tail, false);
	WRITE_ONCE(boost_active, false);
}

static DECLARE_WORK(boost_on_work, input_boost_on_fn);
static DECLARE_DELAYED_WORK(boost_tail_work, input_boost_tail_fn);
static DECLARE_DELAYED_WORK(boost_off_work, input_boost_off_fn);

static void exynos9610_ib_event(struct input_handle *handle,
				unsigned int type, unsigned int code, int value)
{
	unsigned long now;
	bool release = (type == EV_KEY && code == BTN_TOUCH && value == 0) ||
		       (type == EV_ABS && code == ABS_MT_TRACKING_ID && value == -1);

	if (!enabled)
		return;

	if (type != EV_ABS && !(type == EV_KEY && code == BTN_TOUCH))
		return;

	if (release)
		return;

	now = jiffies;
	if (READ_ONCE(boost_active) &&
	    time_before(now, READ_ONCE(last_boost_jiffies) + msecs_to_jiffies(40)))
		return;

	WRITE_ONCE(last_boost_jiffies, now);
	if (ib_wq) {
		if (!READ_ONCE(boost_active) || READ_ONCE(boost_in_tail))
			queue_work(ib_wq, &boost_on_work);

		mod_delayed_work(ib_wq, &boost_tail_work,
				 msecs_to_jiffies(duration_ms ?: 130));
		mod_delayed_work(ib_wq, &boost_off_work,
				 msecs_to_jiffies((duration_ms ?: 130) + tail_duration_ms));
	}
}

static int exynos9610_ib_connect(struct input_handler *handler,
				 struct input_dev *dev,
				 const struct input_device_id *id)
{
	struct input_handle *handle;
	int ret;

	handle = kzalloc(sizeof(*handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;

	handle->dev = dev;
	handle->handler = handler;
	handle->name = "exynos9610_input_boost";

	ret = input_register_handle(handle);
	if (ret)
		goto err_free;

	ret = input_open_device(handle);
	if (ret)
		goto err_unreg;

	return 0;

err_unreg:
	input_unregister_handle(handle);
err_free:
	kfree(handle);
	return ret;
}

static void exynos9610_ib_disconnect(struct input_handle *handle)
{
	input_close_device(handle);
	input_unregister_handle(handle);
	kfree(handle);
}

static const struct input_device_id exynos9610_ib_ids[] = {
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT | INPUT_DEVICE_ID_MATCH_ABSBIT,
		.evbit = { BIT_MASK(EV_ABS) },
		.absbit = { [BIT_WORD(ABS_MT_POSITION_X)] = BIT_MASK(ABS_MT_POSITION_X) },
	},
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT | INPUT_DEVICE_ID_MATCH_KEYBIT,
		.evbit = { BIT_MASK(EV_KEY) },
		.keybit = { [BIT_WORD(BTN_TOUCH)] = BIT_MASK(BTN_TOUCH) },
	},
	{ },
};
MODULE_DEVICE_TABLE(input, exynos9610_ib_ids);

static struct input_handler exynos9610_ib_handler = {
	.event = exynos9610_ib_event,
	.connect = exynos9610_ib_connect,
	.disconnect = exynos9610_ib_disconnect,
	.name = "exynos9610_input_boost",
	.id_table = exynos9610_ib_ids,
};

static int __init exynos9610_input_boost_init(void)
{
	int ret;

	ib_wq = alloc_ordered_workqueue("exynos9610_ib", WQ_HIGHPRI);
	if (!ib_wq)
		return -ENOMEM;

	ret = input_register_handler(&exynos9610_ib_handler);
	if (ret) {
		destroy_workqueue(ib_wq);
		ib_wq = NULL;
	}
	return ret;
}
static void __exit exynos9610_input_boost_exit(void)
{
	input_unregister_handler(&exynos9610_ib_handler);
	if (ib_wq) {
		cancel_work_sync(&boost_on_work);
		cancel_delayed_work_sync(&boost_tail_work);
		cancel_delayed_work_sync(&boost_off_work);
		destroy_workqueue(ib_wq);
		ib_wq = NULL;
	}
	if (little_ready) {
		freq_qos_remove_request(&little_req);
		little_ready = false;
	}
	if (big_ready) {
		freq_qos_remove_request(&big_req);
		big_ready = false;
	}
	if (exynos_pm_qos_request_active(&mif_req))
		exynos_pm_qos_remove_request(&mif_req);
}
late_initcall(exynos9610_input_boost_init);
module_exit(exynos9610_input_boost_exit);
MODULE_LICENSE("GPL");
