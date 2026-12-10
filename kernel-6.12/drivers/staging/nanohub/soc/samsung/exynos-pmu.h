/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _NANOHUB_EXYNOS_PMU_H
#define _NANOHUB_EXYNOS_PMU_H

#include <linux/mfd/syscon.h>
#include <linux/regmap.h>

static inline int chub_exynos_pmu_read(unsigned int offset, unsigned int *val)
{
	static struct regmap *pmu_map;

	if (!pmu_map) {
		struct regmap *m = syscon_regmap_lookup_by_compatible("samsung,exynos9610-pmu");

		if (IS_ERR(m))
			return -ENODEV;
		pmu_map = m;
	}
	return regmap_read(pmu_map, offset, val);
}

#define exynos_pmu_read chub_exynos_pmu_read

#endif
