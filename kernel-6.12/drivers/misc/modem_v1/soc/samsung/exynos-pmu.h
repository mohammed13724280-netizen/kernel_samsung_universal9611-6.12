/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _MODEM_V1_EXYNOS_PMU_H
#define _MODEM_V1_EXYNOS_PMU_H

int exynos_pmu_read(unsigned int offset, unsigned int *val);
int exynos_pmu_write(unsigned int offset, unsigned int val);
int exynos_pmu_update(unsigned int offset, unsigned int mask, unsigned int val);

int cal_cp_init(void);
int cal_cp_status(void);
int cal_cp_reset_assert(void);
int cal_cp_reset_release(void);
int cal_cp_reset_req_clear(void);
int cal_cp_enable_dump_pc_no_pg(void);
int cal_cp_disable_dump_pc_no_pg(void);

#endif
