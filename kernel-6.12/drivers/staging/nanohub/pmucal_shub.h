/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __NANOHUB_PMUCAL_SHUB_H__
#define __NANOHUB_PMUCAL_SHUB_H__

#include <linux/arm-smccc.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/types.h>

#ifndef SMC_CMD_CONN_IF
#define SMC_CMD_CONN_IF		(0x82000710)
#endif
#ifndef EXYNOS_SHUB
#define EXYNOS_SHUB		(2ULL)
#endif
#ifndef EXYNOS_SET_CONN_TZPC
#define EXYNOS_SET_CONN_TZPC	(0)
#endif

static inline int exynos_smc(unsigned long cmd, unsigned long arg1,
			     unsigned long arg2, unsigned long arg3)
{
	struct arm_smccc_res res;

	arm_smccc_smc(cmd, arg1, arg2, arg3, 0, 0, 0, 0, &res);
	return (int)res.a0;
}

enum pmucal_shub_op {
	PMUCAL_SHUB_WRITE,
	PMUCAL_SHUB_WAIT,
};

struct pmucal_shub_seq {
	enum pmucal_shub_op op;
	u32 offset;
	u32 mask;
	u32 val;
};

#define EXYNOS9611_PMU_BASE	0x11860000
#define EXYNOS9611_PMU_SIZE	0x10000

static inline int pmucal_shub_run_seq(const struct pmucal_shub_seq *seq, size_t count)
{
	static void __iomem *pmu_base;
	size_t i;

	if (!pmu_base) {
		pmu_base = ioremap(EXYNOS9611_PMU_BASE, EXYNOS9611_PMU_SIZE);
		if (!pmu_base)
			return -ENOMEM;
	}

	for (i = 0; i < count; i++) {
		u32 reg;
		int retry = 1000;

		if (seq[i].op == PMUCAL_SHUB_WRITE) {
			reg = readl(pmu_base + seq[i].offset);
			reg = (reg & ~seq[i].mask) | (seq[i].val & seq[i].mask);
			writel(reg, pmu_base + seq[i].offset);
		} else {
			while (retry--) {
				reg = readl(pmu_base + seq[i].offset);
				if ((reg & seq[i].mask) == seq[i].val)
					break;
				udelay(10);
			}
			if (retry < 0) {
				pr_err("pmucal_shub: timeout at offset 0x%x (val=0x%x)\n",
				       seq[i].offset, reg);
				return -ETIMEDOUT;
			}
		}
	}

	return 0;
}

static inline int pmucal_shub_reset_assert(void)
{
	static const struct pmucal_shub_seq seq[] = {
		{ PMUCAL_SHUB_WRITE, 0x3D20, 0x1, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x3D24, 0x1, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2C68, 0x3, 0x3 },
		{ PMUCAL_SHUB_WRITE, 0x2C60, 0x7, 0x6 },
		{ PMUCAL_SHUB_WAIT,  0x2C64, 0x7, 0x6 },
		{ PMUCAL_SHUB_WRITE, 0x2CE0, 0x3, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x2CE4, 0x3, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2D80, 0x3, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x2D84, 0x3, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2B80, 0x3, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x2B84, 0x3, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2A60, 0x3, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x2A64, 0x3, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2C60, 0x7, 0x0 },
		{ PMUCAL_SHUB_WAIT,  0x2C64, 0x7, 0x0 },
		{ PMUCAL_SHUB_WRITE, 0x2C68, 0x3, 0x0 },
	};

	return pmucal_shub_run_seq(seq, ARRAY_SIZE(seq));
}

static inline int pmucal_shub_reset_release_config(void)
{
	static const struct pmucal_shub_seq seq[] = {
		{ PMUCAL_SHUB_WRITE, 0x2CE0, 0x3, 0x3 },
		{ PMUCAL_SHUB_WAIT,  0x2CE4, 0x3, 0x3 },
		{ PMUCAL_SHUB_WRITE, 0x2A60, 0x3, 0x3 },
		{ PMUCAL_SHUB_WAIT,  0x2A64, 0x3, 0x3 },
		{ PMUCAL_SHUB_WRITE, 0x2B80, 0x3, 0x3 },
		{ PMUCAL_SHUB_WAIT,  0x2B84, 0x3, 0x3 },
		{ PMUCAL_SHUB_WRITE, 0x2D80, 0x3, 0x3 },
		{ PMUCAL_SHUB_WAIT,  0x2D84, 0x3, 0x3 },
		{ PMUCAL_SHUB_WRITE, 0x2C60, 0x7, 0x7 },
		{ PMUCAL_SHUB_WAIT,  0x2C64, 0x7, 0x7 },
	};

	return pmucal_shub_run_seq(seq, ARRAY_SIZE(seq));
}

static inline int pmucal_shub_reset_release(void)
{
	static const struct pmucal_shub_seq seq[] = {
		{ PMUCAL_SHUB_WRITE, 0x3D20, 0x1, 0x1 },
		{ PMUCAL_SHUB_WRITE, 0x3D28, (0x1 << 15), (0x1 << 15) },
		{ PMUCAL_SHUB_WAIT,  0x3D24, 0x1, 0x1 },
	};

	return pmucal_shub_run_seq(seq, ARRAY_SIZE(seq));
}

#endif
