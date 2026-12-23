// SPDX-License-Identifier: GPL-2.0

#include <linux/devfreq.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <soc/samsung/exynos_acpm_dvfs.h>
#include <soc/samsung/exynos_pm_qos.h>

#include "governor.h"

struct exynos9610_df_desc {
	const char *name;
	unsigned int acpm_id;
	int qos_min_class;
	int qos_max_class;
	unsigned long default_khz;
	unsigned long suspend_khz;
	const unsigned long *freqs_khz;
	unsigned int num_freqs;
};

struct exynos9610_df_dev {
	struct device dev;
	const struct exynos9610_df_desc *desc;
	struct devfreq *df;
	struct devfreq_dev_profile profile;
	struct notifier_block nb_min;
	struct notifier_block nb_max;
	struct delayed_work qos_work;
	unsigned long cur_khz;
};

static const unsigned long mif_freqs_khz[] = {
	419000, 546000, 676000, 845000, 1014000,
	1352000, 1539000, 1794000, 2093000,
};

static const unsigned long int_freqs_khz[] = {
	100000, 133000, 200000, 333000, 400000, 533000, 667000,
};

static const unsigned long disp_freqs_khz[] = {
	167000, 333000, 400000, 533000,
};

static const unsigned long intcam_freqs_khz[] = {
	650000, 690000,
};

static const unsigned long cam_freqs_khz[] = {
	640000, 690000, 700000,
};

static const unsigned long aud_freqs_khz[] = {
	393000, 590000, 1180000,
};

static const struct exynos9610_df_desc exynos9610_df_descs[] = {
	{
		.name = "devfreq_mif",
		.acpm_id = ACPM_DVFS_ID_MIF,
		.qos_min_class = PM_QOS_BUS_THROUGHPUT,
		.qos_max_class = PM_QOS_BUS_THROUGHPUT_MAX,
		.default_khz = 676000,
		.suspend_khz = 419000,
		.freqs_khz = mif_freqs_khz,
		.num_freqs = ARRAY_SIZE(mif_freqs_khz),
	},
	{
		.name = "devfreq_int",
		.acpm_id = ACPM_DVFS_ID_INT,
		.qos_min_class = PM_QOS_DEVICE_THROUGHPUT,
		.qos_max_class = PM_QOS_DEVICE_THROUGHPUT_MAX,
		.default_khz = 100000,
		.suspend_khz = 100000,
		.freqs_khz = int_freqs_khz,
		.num_freqs = ARRAY_SIZE(int_freqs_khz),
	},
	{
		.name = "devfreq_disp",
		.acpm_id = ACPM_DVFS_ID_DISP,
		.qos_min_class = PM_QOS_DISPLAY_THROUGHPUT,
		.qos_max_class = PM_QOS_DISPLAY_THROUGHPUT_MAX,
		.default_khz = 167000,
		.suspend_khz = 167000,
		.freqs_khz = disp_freqs_khz,
		.num_freqs = ARRAY_SIZE(disp_freqs_khz),
	},
	{
		.name = "devfreq_intcam",
		.acpm_id = ACPM_DVFS_ID_INTCAM,
		.qos_min_class = PM_QOS_INTCAM_THROUGHPUT,
		.qos_max_class = PM_QOS_INTCAM_THROUGHPUT_MAX,
		.default_khz = 650000,
		.suspend_khz = 650000,
		.freqs_khz = intcam_freqs_khz,
		.num_freqs = ARRAY_SIZE(intcam_freqs_khz),
	},
	{
		.name = "devfreq_cam",
		.acpm_id = ACPM_DVFS_ID_CAM,
		.qos_min_class = PM_QOS_CAM_THROUGHPUT,
		.qos_max_class = PM_QOS_CAM_THROUGHPUT_MAX,
		.default_khz = 640000,
		.suspend_khz = 640000,
		.freqs_khz = cam_freqs_khz,
		.num_freqs = ARRAY_SIZE(cam_freqs_khz),
	},
	{
		.name = "devfreq_aud",
		.acpm_id = ACPM_DVFS_ID_AUD,
		.qos_min_class = PM_QOS_AUD_THROUGHPUT,
		.qos_max_class = PM_QOS_AUD_THROUGHPUT_MAX,
		.default_khz = 393000,
		.suspend_khz = 393000,
		.freqs_khz = aud_freqs_khz,
		.num_freqs = ARRAY_SIZE(aud_freqs_khz),
	},
};

static struct exynos_pm_qos_request int_mif_skew_qos;
static struct exynos_pm_qos_request mif_int_qos;
static struct exynos_pm_qos_request boot_mif_qos;
static struct exynos_pm_qos_request boot_int_qos;
static unsigned long cur_int_mif_floor;
static unsigned long cur_mif_int_floor;
static bool df_suspended;

static void exynos9610_df_boot_release(struct work_struct *work)
{
	if (exynos_pm_qos_request_active(&boot_mif_qos))
		exynos_pm_qos_update_request(&boot_mif_qos, 0);
	if (exynos_pm_qos_request_active(&boot_int_qos))
		exynos_pm_qos_update_request(&boot_int_qos, 0);
	pr_info("exynos9610-devfreq: released 40s MIF/INT boot floor\n");
}
static DECLARE_DELAYED_WORK(boot_qos_work, exynos9610_df_boot_release);

static int exynos9610_df_target(struct device *dev, unsigned long *freq,
				u32 flags)
{
	struct exynos9610_df_dev *edev =
		container_of(dev, struct exynos9610_df_dev, dev);
	const struct exynos9610_df_desc *d = edev->desc;
	unsigned long qos_min, qos_max, target_hz, freq_khz;
	struct dev_pm_opp *opp;
	int ret;

	if (READ_ONCE(df_suspended))
		return 0;

	qos_min = max_t(unsigned long, d->default_khz,
			exynos_pm_qos_request(d->qos_min_class));
	qos_max = exynos_pm_qos_request(d->qos_max_class);

	target_hz = qos_min * 1000;
	if (qos_max != INT_MAX && target_hz > qos_max * 1000)
		target_hz = qos_max * 1000;

	opp = devfreq_recommended_opp(dev, &target_hz, flags);
	if (IS_ERR(opp))
		return PTR_ERR(opp);
	target_hz = dev_pm_opp_get_freq(opp);
	dev_pm_opp_put(opp);

	freq_khz = target_hz / 1000;
	if (freq_khz == edev->cur_khz) {
		*freq = target_hz;
		return 0;
	}

	if (d->acpm_id == ACPM_DVFS_ID_MIF || d->acpm_id == ACPM_DVFS_ID_INT) {
		ret = exynos_acpm_dvfs_set_rate(d->acpm_id, freq_khz);
		if (ret)
			return ret;
	}

	WRITE_ONCE(edev->cur_khz, freq_khz);
	*freq = target_hz;

	if (d->acpm_id == ACPM_DVFS_ID_INT &&
	    exynos_pm_qos_request_active(&int_mif_skew_qos)) {
		unsigned long mif_floor = 0;

		if (freq_khz > READ_ONCE(cur_mif_int_floor)) {
			if (freq_khz >= 667000)
				mif_floor = 1352000;
			else if (freq_khz >= 533000)
				mif_floor = 1014000;
			else if (freq_khz >= 400000)
				mif_floor = 845000;
		}
		if (mif_floor != READ_ONCE(cur_int_mif_floor)) {
			WRITE_ONCE(cur_int_mif_floor, mif_floor);
			exynos_pm_qos_update_request(&int_mif_skew_qos, mif_floor);
		}
	}

	if (d->acpm_id == ACPM_DVFS_ID_MIF &&
	    exynos_pm_qos_request_active(&mif_int_qos)) {
		unsigned long int_floor = 0;

		if (freq_khz >= 2093000)
			int_floor = 667000;
		else if (freq_khz >= 1794000)
			int_floor = 533000;
		else if (freq_khz >= 1352000)
			int_floor = 400000;
		else if (freq_khz >= 1014000)
			int_floor = 333000;
		else if (freq_khz >= 845000)
			int_floor = 200000;
		if (int_floor != READ_ONCE(cur_mif_int_floor)) {
			WRITE_ONCE(cur_mif_int_floor, int_floor);
			exynos_pm_qos_update_request(&mif_int_qos, int_floor);
		}
	}

	return 0;
}

static int exynos9610_df_get_cur_freq(struct device *dev, unsigned long *freq)
{
	struct exynos9610_df_dev *edev =
		container_of(dev, struct exynos9610_df_dev, dev);

	*freq = edev->cur_khz * 1000;
	return 0;
}

static void exynos9610_df_qos_work(struct work_struct *work)
{
	struct exynos9610_df_dev *edev =
		container_of(to_delayed_work(work),
			     struct exynos9610_df_dev, qos_work);

	if (edev->df) {
		mutex_lock(&edev->df->lock);
		update_devfreq(edev->df);
		mutex_unlock(&edev->df->lock);
	}
}

static void exynos9610_df_qos_notify(struct exynos9610_df_dev *edev)
{
	if (!READ_ONCE(df_suspended) && edev->df) {
		unsigned long qos_min = exynos_pm_qos_request(edev->desc->qos_min_class);
		unsigned long qos_max = exynos_pm_qos_request(edev->desc->qos_max_class);
		unsigned long cur = READ_ONCE(edev->cur_khz);

		if (qos_min > cur || (qos_max != INT_MAX && qos_max < cur))
			mod_delayed_work(system_highpri_wq, &edev->qos_work, 0);
		else
			mod_delayed_work(system_highpri_wq, &edev->qos_work,
					 msecs_to_jiffies(10));
	}
}

static int exynos9610_df_qos_nb_min(struct notifier_block *nb,
				    unsigned long val, void *v)
{
	struct exynos9610_df_dev *edev =
		container_of(nb, struct exynos9610_df_dev, nb_min);

	exynos9610_df_qos_notify(edev);
	return NOTIFY_OK;
}

static int exynos9610_df_qos_nb_max(struct notifier_block *nb,
				    unsigned long val, void *v)
{
	struct exynos9610_df_dev *edev =
		container_of(nb, struct exynos9610_df_dev, nb_max);

	exynos9610_df_qos_notify(edev);
	return NOTIFY_OK;
}

static void exynos9610_df_release(struct device *dev)
{
	struct exynos9610_df_dev *edev =
		container_of(dev, struct exynos9610_df_dev, dev);

	kfree(edev);
}

static int exynos9610_df_probe(struct platform_device *pdev)
{
	struct exynos9610_df_dev **edevs;
	int i, j, ret;

	ret = exynos_acpm_dvfs_set_init_freq(ACPM_DVFS_ID_MIF, 2093000);
	if (ret == -EPROBE_DEFER)
		return -EPROBE_DEFER;
	dev_info(&pdev->dev, "ACPM MIF set_init_freq(2093000): ret=%d\n", ret);
	ret = exynos_acpm_dvfs_set_init_freq(ACPM_DVFS_ID_INT, 667000);
	dev_info(&pdev->dev, "ACPM INT set_init_freq(667000): ret=%d\n", ret);

	edevs = devm_kcalloc(&pdev->dev, ARRAY_SIZE(exynos9610_df_descs),
			     sizeof(*edevs), GFP_KERNEL);
	if (!edevs)
		return -ENOMEM;

	exynos_pm_qos_add_request(&int_mif_skew_qos, PM_QOS_BUS_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&mif_int_qos, PM_QOS_DEVICE_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&boot_mif_qos, PM_QOS_BUS_THROUGHPUT, 2093000);
	exynos_pm_qos_add_request(&boot_int_qos, PM_QOS_DEVICE_THROUGHPUT, 667000);
	schedule_delayed_work(&boot_qos_work, msecs_to_jiffies(40000));

	for (i = 0; i < ARRAY_SIZE(exynos9610_df_descs); i++) {
		const struct exynos9610_df_desc *d = &exynos9610_df_descs[i];
		struct exynos9610_df_dev *edev;

		edev = kzalloc(sizeof(*edev), GFP_KERNEL);
		if (!edev)
			continue;

		edev->desc = d;
		edev->dev.parent = &pdev->dev;
		edev->dev.release = exynos9610_df_release;
		dev_set_name(&edev->dev, "%s", d->name);
		ret = device_register(&edev->dev);
		if (ret) {
			put_device(&edev->dev);
			continue;
		}

		for (j = 0; j < d->num_freqs; j++)
			dev_pm_opp_add(&edev->dev, d->freqs_khz[j] * 1000, 0);

		if (d->acpm_id == ACPM_DVFS_ID_MIF)
			edev->cur_khz = 2093000;
		else if (d->acpm_id == ACPM_DVFS_ID_INT)
			edev->cur_khz = 667000;
		else
			edev->cur_khz = d->default_khz;

		edev->profile.initial_freq = d->default_khz * 1000;
		edev->profile.polling_ms = 0;
		edev->profile.target = exynos9610_df_target;
		edev->profile.get_cur_freq = exynos9610_df_get_cur_freq;

		edev->df = devm_devfreq_add_device(&edev->dev, &edev->profile,
						   DEVFREQ_GOV_USERSPACE, NULL);
		if (IS_ERR(edev->df)) {
			dev_warn(&pdev->dev, "failed to register %s: %ld\n",
				 d->name, PTR_ERR(edev->df));
			edev->df = NULL;
			device_unregister(&edev->dev);
			continue;
		}

		INIT_DELAYED_WORK(&edev->qos_work, exynos9610_df_qos_work);
		edev->nb_min.notifier_call = exynos9610_df_qos_nb_min;
		edev->nb_max.notifier_call = exynos9610_df_qos_nb_max;
		exynos_pm_qos_add_notifier(d->qos_min_class, &edev->nb_min);
		exynos_pm_qos_add_notifier(d->qos_max_class, &edev->nb_max);
		if (d->acpm_id == ACPM_DVFS_ID_MIF || d->acpm_id == ACPM_DVFS_ID_INT)
			mod_delayed_work(system_highpri_wq, &edev->qos_work, 0);
		edevs[i] = edev;
	}

	platform_set_drvdata(pdev, edevs);
	dev_info(&pdev->dev, "Exynos 9610/9611 ACPM MIF/INT/BUS devfreq registered\n");
	return 0;
}

static int exynos9610_df_suspend(struct device *dev)
{
	struct exynos9610_df_dev **edevs = dev_get_drvdata(dev);
	int i;

	if (!edevs)
		return 0;

	WRITE_ONCE(df_suspended, true);

	for (i = 0; i < ARRAY_SIZE(exynos9610_df_descs); i++) {
		if (edevs[i])
			cancel_delayed_work_sync(&edevs[i]->qos_work);
	}

	if (exynos_pm_qos_request_active(&int_mif_skew_qos) && cur_int_mif_floor) {
		cur_int_mif_floor = 0;
		exynos_pm_qos_update_request(&int_mif_skew_qos, 0);
	}
	if (exynos_pm_qos_request_active(&mif_int_qos) && cur_mif_int_floor) {
		cur_mif_int_floor = 0;
		exynos_pm_qos_update_request(&mif_int_qos, 0);
	}

	for (i = 0; i < ARRAY_SIZE(exynos9610_df_descs); i++) {
		if (edevs[i] &&
		    (edevs[i]->desc->acpm_id == ACPM_DVFS_ID_MIF ||
		     edevs[i]->desc->acpm_id == ACPM_DVFS_ID_INT)) {
			exynos_acpm_dvfs_set_release(edevs[i]->desc->acpm_id,
						     false);
			exynos_acpm_dvfs_set_rate(edevs[i]->desc->acpm_id,
						  edevs[i]->desc->suspend_khz);
			WRITE_ONCE(edevs[i]->cur_khz, edevs[i]->desc->suspend_khz);
		}
	}
	return 0;
}

static int exynos9610_df_resume(struct device *dev)
{
	struct exynos9610_df_dev **edevs = dev_get_drvdata(dev);
	int i;

	if (!edevs)
		return 0;

	WRITE_ONCE(df_suspended, false);

	for (i = 0; i < ARRAY_SIZE(exynos9610_df_descs); i++) {
		if (edevs[i] &&
		    (edevs[i]->desc->acpm_id == ACPM_DVFS_ID_MIF ||
		     edevs[i]->desc->acpm_id == ACPM_DVFS_ID_INT))
			exynos_acpm_dvfs_set_release(edevs[i]->desc->acpm_id,
						     true);
	}
	for (i = 0; i < ARRAY_SIZE(exynos9610_df_descs); i++) {
		if (edevs[i] && edevs[i]->df) {
			mutex_lock(&edevs[i]->df->lock);
			update_devfreq(edevs[i]->df);
			mutex_unlock(&edevs[i]->df->lock);
		}
	}
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(exynos9610_df_pm_ops,
				exynos9610_df_suspend, exynos9610_df_resume);

static struct platform_driver exynos9610_df_driver = {
	.probe = exynos9610_df_probe,
	.driver = {
		.name = "exynos9610-devfreq",
		.pm = pm_sleep_ptr(&exynos9610_df_pm_ops),
	},
};

static struct platform_device *exynos9610_df_pdev;

static int __init exynos9610_df_init(void)
{
	int ret;

	ret = platform_driver_register(&exynos9610_df_driver);
	if (ret)
		return ret;

	exynos9610_df_pdev = platform_device_register_simple("exynos9610-devfreq",
							     -1, NULL, 0);
	if (IS_ERR(exynos9610_df_pdev)) {
		ret = PTR_ERR(exynos9610_df_pdev);
		platform_driver_unregister(&exynos9610_df_driver);
		return ret;
	}

	return 0;
}
late_initcall(exynos9610_df_init);
MODULE_LICENSE("GPL");
