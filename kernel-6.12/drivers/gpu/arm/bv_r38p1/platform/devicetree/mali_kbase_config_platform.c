// SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note
/*
 *
 * (C) COPYRIGHT 2021-2022 ARM Limited. All rights reserved.
 *
 * This program is free software and is provided to you under the terms of the
 * GNU General Public License version 2 as published by the Free Software
 * Foundation, and any use by you of this program is subject to the terms
 * of such GNU license.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you can access it online at
 * http://www.gnu.org/licenses/gpl-2.0.html.
 *
 */

#include <mali_kbase.h>
#include <mali_kbase_defs.h>
#include <mali_kbase_config.h>
#include "mali_kbase_config_platform.h"
#include <device/mali_kbase_device.h>
#include <mali_kbase_hwaccess_time.h>
#include <gpu/mali_kbase_gpu_regmap.h>

#include <linux/cpufreq.h>
#include <linux/kthread.h>
#include <linux/mutex.h>
#include <linux/pm_qos.h>
#include <soc/samsung/bts.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <linux/wait.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/gcd.h>
#include <asm/arch_timer.h>

static DEFINE_MUTEX(exynos_qos_lock);
static struct freq_qos_request little_qos;
static struct freq_qos_request big_qos;
static struct exynos_pm_qos_request mif_qos;
static bool little_qos_ready;
static bool big_qos_ready;
static s32 cur_little_khz;
static s32 cur_mif_khz;
static int cur_bts_g3d;

static const struct {
	unsigned long gpu_hz;
	s32 little_khz;
	s32 mif_khz;
} exynos9610_gpu_cpu_qos[] = {
	{ 845000000UL, 1638000, 2093000 },
	{ 764000000UL, 1534000, 1794000 },
	{ 683000000UL, 1326000, 1539000 },
	{ 572000000UL, 1157000, 1352000 },
	{ 546000000UL, 1014000, 1014000 },
	{ 455000000UL,  702000,  845000 },
	{ 385000000UL,  598000,  546000 },
	{ 260000000UL,       0,  419000 },
	{ 156000000UL,       0,  419000 },
};

static void exynos_qos_init_one(unsigned int cpu, struct freq_qos_request *req,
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

static void exynos_egl_boost_work_fn(struct work_struct *work)
{
	mutex_lock(&exynos_qos_lock);
	if (big_qos_ready)
		freq_qos_update_request(&big_qos, 0);
	mutex_unlock(&exynos_qos_lock);
}

static DECLARE_DELAYED_WORK(exynos_egl_boost_work, exynos_egl_boost_work_fn);

void kbase_exynos_qos_update(unsigned long gpu_hz)
{
	s32 target_khz = 0;
	s32 target_mif_khz = 0;
	int target_bts = gpu_hz >= 764000000UL ? 1 : 0;
	size_t i;

	for (i = 0; i < ARRAY_SIZE(exynos9610_gpu_cpu_qos); i++) {
		if (gpu_hz >= exynos9610_gpu_cpu_qos[i].gpu_hz) {
			target_khz = exynos9610_gpu_cpu_qos[i].little_khz;
			target_mif_khz = exynos9610_gpu_cpu_qos[i].mif_khz;
			break;
		}
	}

	mutex_lock(&exynos_qos_lock);
	exynos_qos_init_one(0, &little_qos, &little_qos_ready);
	if (little_qos_ready && target_khz != cur_little_khz) {
		freq_qos_update_request(&little_qos, target_khz);
		cur_little_khz = target_khz;
	}
	if (!exynos_pm_qos_request_active(&mif_qos))
		exynos_pm_qos_add_request(&mif_qos, PM_QOS_BUS_THROUGHPUT, 0);
	if (exynos_pm_qos_request_active(&mif_qos) && target_mif_khz != cur_mif_khz) {
		exynos_pm_qos_update_request(&mif_qos, target_mif_khz);
		cur_mif_khz = target_mif_khz;
	}
	if (target_bts != cur_bts_g3d) {
		bts_update_scen(BS_G3D_PERFORMANCE, target_bts);
		cur_bts_g3d = target_bts;
	}
	mutex_unlock(&exynos_qos_lock);
}

void kbase_exynos_qos_reset(void)
{
	cancel_delayed_work_sync(&exynos_egl_boost_work);

	mutex_lock(&exynos_qos_lock);
	if (big_qos_ready)
		freq_qos_update_request(&big_qos, 0);
	if (little_qos_ready && cur_little_khz != 0) {
		freq_qos_update_request(&little_qos, 0);
		cur_little_khz = 0;
	}
	if (exynos_pm_qos_request_active(&mif_qos) && cur_mif_khz != 0) {
		exynos_pm_qos_update_request(&mif_qos, 0);
		cur_mif_khz = 0;
	}
	if (cur_bts_g3d) {
		bts_update_scen(BS_G3D_PERFORMANCE, 0);
		cur_bts_g3d = 0;
	}
	mutex_unlock(&exynos_qos_lock);
}

void kbase_exynos_qos_egl_boost(void)
{
	mutex_lock(&exynos_qos_lock);
	exynos_qos_init_one(4, &big_qos, &big_qos_ready);
	if (big_qos_ready) {
		freq_qos_update_request(&big_qos, 1248000);
		mod_delayed_work(system_wq, &exynos_egl_boost_work,
				 msecs_to_jiffies(30));
	}
	mutex_unlock(&exynos_qos_lock);
}

static void kbase_exynos_platform_term(struct kbase_device *kbdev)
{
	kbase_exynos_qos_reset();

	mutex_lock(&exynos_qos_lock);
	if (little_qos_ready) {
		freq_qos_remove_request(&little_qos);
		little_qos_ready = false;
		cur_little_khz = 0;
	}
	if (big_qos_ready) {
		freq_qos_remove_request(&big_qos);
		big_qos_ready = false;
	}
	if (exynos_pm_qos_request_active(&mif_qos))
		exynos_pm_qos_remove_request(&mif_qos);
	mutex_unlock(&exynos_qos_lock);
}

struct kbase_platform_funcs_conf platform_funcs = {
	.platform_init_func = NULL,
	.platform_term_func = kbase_exynos_platform_term,
	.platform_late_init_func = NULL,
	.platform_late_term_func = NULL,
};
