/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _GNSS_IF_EXYNOS_PMU_H
#define _GNSS_IF_EXYNOS_PMU_H

#define exynos_pmu_read		gnss_exynos_pmu_read
#define exynos_pmu_write	gnss_exynos_pmu_write
#define exynos_pmu_update	gnss_exynos_pmu_update

int gnss_exynos_pmu_read(unsigned int offset, unsigned int *val);
int gnss_exynos_pmu_write(unsigned int offset, unsigned int val);
int gnss_exynos_pmu_update(unsigned int offset, unsigned int mask, unsigned int val);

int cal_gnss_init(void);
int cal_gnss_status(void);
int cal_gnss_reset_assert(void);
int cal_gnss_reset_release(void);
int cal_gnss_reset_req_clear(void);

#endif
