// SPDX-License-Identifier: GPL-2.0

#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/mfd/syscon.h>
#include <linux/regmap.h>
#include "linux/smc.h"
#include "soc/samsung/exynos-pmu.h"

#define SMC_ID_CP_CTRL			0x82000700
#define CP_SMC_READ_CTRL		0x3
#define CP_SMC_WRITE_CTRL		0x4
#define CP_SMC_CTRL_S			0
#define CP_SMC_CTRL_NS			1

#define CP_CTRL_NS			0x0030
#define CP_CTRL_S			0x0034
#define CENTRAL_SEQ_CP_CFG		0x0280
#define CENTRAL_SEQ_CP_STAT		0x0284
#define RESET_SEQUENCER_STATUS		0x0504
#define RESET_AHEAD_CP_SYS_PWR_REG	0x1320
#define CLEANY_BUS_CP_SYS_PWR_REG	0x1324
#define LOGIC_RESET_CP_SYS_PWR_REG	0x1328
#define TCXO_GATE_CP_SYS_PWR_REG	0x132c
#define CP_DISABLE_ISO_SYS_PWR_REG	0x1330
#define CP_RESET_ISO_SYS_PWR_REG	0x1334
#define CP_DUMP_PC_SYS_PWR_REG		0x1338
#define CLEANY_BUS_CP_CFG		0x3920
#define CLEANY_BUS_CP_STAT		0x3924
#define PMU_SHARED_PWR_REQ_CP_STAT	0x8004

static struct regmap *cp_pmu_regmap(void)
{
	static struct regmap *pmu_map;

	if (!pmu_map) {
		struct regmap *m = syscon_regmap_lookup_by_compatible("samsung,exynos9610-pmu");

		if (!IS_ERR(m))
			pmu_map = m;
		else
			return NULL;
	}
	return pmu_map;
}

static bool cp_smc_reg(unsigned int offset, unsigned int *reg_id)
{
	if (offset == CP_CTRL_S) {
		*reg_id = CP_SMC_CTRL_S;
		return true;
	}
	if (offset == CP_CTRL_NS) {
		*reg_id = CP_SMC_CTRL_NS;
		return true;
	}
	return false;
}

int exynos_pmu_read(unsigned int offset, unsigned int *val)
{
	unsigned int reg_id;

	if (cp_smc_reg(offset, &reg_id)) {
		unsigned long low, high;

		low = exynos_smc(SMC_ID_CP_CTRL, CP_SMC_READ_CTRL, 0, reg_id);
		if (low & 0xffff)
			return -EIO;
		high = exynos_smc(SMC_ID_CP_CTRL, CP_SMC_READ_CTRL, 1, reg_id);
		if (high & 0xffff)
			return -EIO;
		*val = ((high >> 16) << 16) | ((low >> 16) & 0xffff);
		return 0;
	}

	struct regmap *m = cp_pmu_regmap();

	return m ? regmap_read(m, offset, val) : -ENODEV;
}

int exynos_pmu_write(unsigned int offset, unsigned int val)
{
	unsigned int reg_id;

	if (cp_smc_reg(offset, &reg_id)) {
		int ret = exynos_smc(SMC_ID_CP_CTRL, CP_SMC_WRITE_CTRL, val, reg_id);

		return ret > 0 ? -EIO : 0;
	}

	struct regmap *m = cp_pmu_regmap();

	return m ? regmap_write(m, offset, val) : -ENODEV;
}

int exynos_pmu_update(unsigned int offset, unsigned int mask, unsigned int val)
{
	unsigned int reg_id;

	if (cp_smc_reg(offset, &reg_id)) {
		unsigned int cur = 0;
		int ret = exynos_pmu_read(offset, &cur);

		if (ret)
			return ret;
		cur = (cur & ~mask) | (val & mask);
		return exynos_pmu_write(offset, cur);
	}

	struct regmap *m = cp_pmu_regmap();

	return m ? regmap_update_bits(m, offset, mask, val) : -ENODEV;
}

static int pmu_wait(unsigned int offset, unsigned int mask, unsigned int expected)
{
	struct regmap *m = cp_pmu_regmap();
	unsigned int val = 0;

	if (!m)
		return -ENODEV;

	return regmap_read_poll_timeout(m, offset, val,
					(val & mask) == expected, 100, 100000);
}

int cal_cp_status(void)
{
	unsigned int val = 0;

	if (exynos_pmu_read(RESET_SEQUENCER_STATUS, &val))
		return 0;

	return (val & 0x7) == 0x5 ? 1 : 0;
}

int cal_cp_init(void)
{
	int ret;

	exynos_pmu_update(CP_CTRL_NS, BIT(18), BIT(18));
	exynos_pmu_update(CP_CTRL_S, BIT(0), BIT(0));
	ret = pmu_wait(RESET_SEQUENCER_STATUS, 0x7, 0x5);
	if (ret)
		pr_err("modem_v1: RESET_SEQUENCER_STATUS timeout\n");
	ret = pmu_wait(PMU_SHARED_PWR_REQ_CP_STAT, BIT(0), BIT(0));
	if (ret)
		pr_err("modem_v1: PMU_SHARED_PWR_REQ_CP_STAT timeout\n");
	exynos_pmu_update(CP_CTRL_NS, BIT(20), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(18), 0);
	return ret;
}

int cal_cp_reset_assert(void)
{
	exynos_pmu_update(CENTRAL_SEQ_CP_CFG, BIT(16), 0);
	exynos_pmu_update(RESET_AHEAD_CP_SYS_PWR_REG, 0x3, 0);
	exynos_pmu_update(CLEANY_BUS_CP_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(LOGIC_RESET_CP_SYS_PWR_REG, 0x3, 0);
	exynos_pmu_update(TCXO_GATE_CP_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(CP_DISABLE_ISO_SYS_PWR_REG, BIT(0), BIT(0));
	exynos_pmu_update(CP_RESET_ISO_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(CP_DUMP_PC_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(0), BIT(0));
	udelay(4000);
	return pmu_wait(CENTRAL_SEQ_CP_STAT, GENMASK(23, 16), 0x80 << 16);
}

int cal_cp_reset_release(void)
{
	int ret;

	exynos_pmu_update(CP_CTRL_NS, BIT(18), BIT(18));
	exynos_pmu_update(CP_CTRL_NS, BIT(20), BIT(20));
	exynos_pmu_update(CP_CTRL_NS, BIT(16), BIT(16));
	exynos_pmu_update(CP_CTRL_NS, BIT(0), 0);
	ret = pmu_wait(CENTRAL_SEQ_CP_STAT, GENMASK(23, 16), 0);
	if (ret)
		return ret;
	exynos_pmu_update(CLEANY_BUS_CP_CFG, BIT(0), BIT(0));
	ret = pmu_wait(CLEANY_BUS_CP_STAT, GENMASK(17, 16), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(16), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(20), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(18), 0);
	return ret;
}

int cal_cp_reset_req_clear(void)
{
	return 0;
}

int cal_cp_enable_dump_pc_no_pg(void)
{
	exynos_pmu_update(CP_CTRL_NS, BIT(20), BIT(20));
	exynos_pmu_update(CP_CTRL_NS, BIT(18), BIT(18));
	exynos_pmu_update(CP_CTRL_NS, BIT(17), BIT(17));
	return 0;
}

int cal_cp_disable_dump_pc_no_pg(void)
{
	exynos_pmu_update(CP_CTRL_NS, BIT(17), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(20), 0);
	exynos_pmu_update(CP_CTRL_NS, BIT(18), 0);
	return 0;
}
