/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __SOC_SAMSUNG_EXYNOS_ACPM_DVFS_H
#define __SOC_SAMSUNG_EXYNOS_ACPM_DVFS_H

#define ACPM_DVFS_ID_MIF	0
#define ACPM_DVFS_ID_INT	1
#define ACPM_DVFS_ID_CPUCL0	2
#define ACPM_DVFS_ID_CPUCL1	3
#define ACPM_DVFS_ID_G3D	4
#define ACPM_DVFS_ID_INTCAM	5
#define ACPM_DVFS_ID_CAM	6
#define ACPM_DVFS_ID_DISP	7
#define ACPM_DVFS_ID_AUD	8

#if IS_ENABLED(CONFIG_ARM_EXYNOS_ACPM_DVFS)
int exynos_acpm_dvfs_set_rate(unsigned int id, unsigned long rate_khz);
int exynos_acpm_dvfs_get_rate(unsigned int id, unsigned long *rate_khz);
int exynos_acpm_dvfs_set_init_freq(unsigned int id, unsigned long rate_khz);
int exynos_acpm_dvfs_set_release(unsigned int id, bool active);
#else
static inline int exynos_acpm_dvfs_set_rate(unsigned int id,
					    unsigned long rate_khz)
{
	return -ENODEV;
}
static inline int exynos_acpm_dvfs_get_rate(unsigned int id,
					    unsigned long *rate_khz)
{
	return -ENODEV;
}
static inline int exynos_acpm_dvfs_set_init_freq(unsigned int id,
						 unsigned long rate_khz)
{
	return -ENODEV;
}
#endif

#endif
