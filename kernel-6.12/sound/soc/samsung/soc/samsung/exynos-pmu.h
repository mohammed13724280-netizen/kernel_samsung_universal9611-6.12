/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _SND_SAMSUNG_EXYNOS_PMU_SHIM_H
#define _SND_SAMSUNG_EXYNOS_PMU_SHIM_H

#include <linux/regmap.h>
#include <linux/soc/samsung/exynos-pmu.h>

static inline int exynos_pmu_read(unsigned int offset, unsigned int *val)
{
	struct regmap *pmu = exynos_get_pmu_regmap();

	if (IS_ERR_OR_NULL(pmu))
		return -ENODEV;
	return regmap_read(pmu, offset, val);
}

static inline int exynos_pmu_write(unsigned int offset, unsigned int val)
{
	struct regmap *pmu = exynos_get_pmu_regmap();

	if (IS_ERR_OR_NULL(pmu))
		return -ENODEV;
	return regmap_write(pmu, offset, val);
}

static inline int exynos_pmu_update(unsigned int offset, unsigned int mask,
				    unsigned int val)
{
	struct regmap *pmu = exynos_get_pmu_regmap();

	if (IS_ERR_OR_NULL(pmu))
		return -ENODEV;
	return regmap_update_bits(pmu, offset, mask, val);
}

#endif
