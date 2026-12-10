/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __LINUX_SOC_SAMSUNG_EXYNOS_SOC_H
#define __LINUX_SOC_SAMSUNG_EXYNOS_SOC_H

#include <linux/types.h>

struct exynos_soc_info_data {
	u32 product_id;
	u32 revision;
	u64 unique_id;
};

extern struct exynos_soc_info_data exynos_soc_info;

#endif /* __LINUX_SOC_SAMSUNG_EXYNOS_SOC_H */
