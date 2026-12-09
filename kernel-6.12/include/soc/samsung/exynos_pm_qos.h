/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __SOC_SAMSUNG_EXYNOS_PM_QOS_H
#define __SOC_SAMSUNG_EXYNOS_PM_QOS_H

#include <linux/limits.h>
#include <linux/notifier.h>
#include <linux/plist.h>
#include <linux/workqueue.h>

enum exynos_pm_qos_class {
	EXYNOS_PM_QOS_RESERVED = 0,
	PM_QOS_DEVICE_THROUGHPUT,
	PM_QOS_DEVICE_THROUGHPUT_MAX,
	PM_QOS_INTCAM_THROUGHPUT,
	PM_QOS_INTCAM_THROUGHPUT_MAX,
	PM_QOS_BUS_THROUGHPUT,
	PM_QOS_BUS_THROUGHPUT_MAX,
	PM_QOS_DISPLAY_THROUGHPUT,
	PM_QOS_DISPLAY_THROUGHPUT_MAX,
	PM_QOS_CAM_THROUGHPUT,
	PM_QOS_CAM_THROUGHPUT_MAX,
	PM_QOS_AUD_THROUGHPUT,
	PM_QOS_AUD_THROUGHPUT_MAX,
	PM_QOS_MFC_THROUGHPUT,
	PM_QOS_MFC_THROUGHPUT_MAX,
	EXYNOS_PM_QOS_NUM_CLASSES,
};

#define PM_QOS_DEFAULT_VALUE			(-1)
#define PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE	INT_MAX
#define PM_QOS_DEVICE_THROUGHPUT_MAX_DEFAULT_VALUE INT_MAX

struct exynos_pm_qos_request {
	struct plist_node node;
	int pm_qos_class;
	struct delayed_work work;
};

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
void exynos_pm_qos_add_request(struct exynos_pm_qos_request *req,
			       int pm_qos_class, s32 value);
void exynos_pm_qos_update_request(struct exynos_pm_qos_request *req,
				  s32 new_value);
void exynos_pm_qos_update_request_timeout(struct exynos_pm_qos_request *req,
					  s32 new_value,
					  unsigned long timeout_us);
void exynos_pm_qos_remove_request(struct exynos_pm_qos_request *req);
int exynos_pm_qos_request(int pm_qos_class);
int exynos_pm_qos_request_active(struct exynos_pm_qos_request *req);
int exynos_pm_qos_add_notifier(int pm_qos_class, struct notifier_block *nb);
int exynos_pm_qos_remove_notifier(int pm_qos_class, struct notifier_block *nb);
#else
static inline void exynos_pm_qos_add_request(struct exynos_pm_qos_request *req,
					     int pm_qos_class, s32 value) {}
static inline void exynos_pm_qos_update_request(struct exynos_pm_qos_request *req,
						s32 new_value) {}
static inline void exynos_pm_qos_update_request_timeout(
		struct exynos_pm_qos_request *req, s32 new_value,
		unsigned long timeout_us) {}
static inline void exynos_pm_qos_remove_request(struct exynos_pm_qos_request *req) {}
static inline int exynos_pm_qos_request(int pm_qos_class) { return 0; }
static inline int exynos_pm_qos_request_active(struct exynos_pm_qos_request *req) { return 0; }
static inline int exynos_pm_qos_add_notifier(int pm_qos_class,
					     struct notifier_block *nb) { return 0; }
static inline int exynos_pm_qos_remove_notifier(int pm_qos_class,
						struct notifier_block *nb) { return 0; }
#endif

#endif
