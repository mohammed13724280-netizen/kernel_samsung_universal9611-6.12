// SPDX-License-Identifier: GPL-2.0

#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/mfd/syscon.h>
#include <linux/regmap.h>
#include "soc/samsung/exynos-pmu.h"

#define GNSS_CTRL_NS			0x0040
#define GNSS_CTRL_S			0x0044
#define CENTRAL_SEQ_GNSS_CFG		0x02c0
#define CENTRAL_SEQ_GNSS_STAT		0x02c4
#define RESET_SEQUENCER_STATUS		0x0504
#define RESET_AHEAD_GNSS_SYS_PWR_REG	0x1340
#define CLEANY_BUS_GNSS_SYS_PWR_REG	0x1344
#define LOGIC_RESET_GNSS_SYS_PWR_REG	0x1348
#define TCXO_GATE_GNSS_SYS_PWR_REG	0x134c
#define GNSS_DISABLE_ISO_SYS_PWR_REG	0x1350
#define GNSS_RESET_ISO_SYS_PWR_REG	0x1354
#define EXT_REGULATOR_CON_STATUS	0x3644
#define CLEANY_BUS_GNSS_CFG		0x3a20
#define CLEANY_BUS_GNSS_STAT		0x3a24
#define PMU_SHARED_PWR_REQ_GNSS_STAT	0x800c

static struct regmap *gnss_pmu_regmap(void)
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

int exynos_pmu_read(unsigned int offset, unsigned int *val)
{
	struct regmap *m = gnss_pmu_regmap();

	return m ? regmap_read(m, offset, val) : -ENODEV;
}

int exynos_pmu_write(unsigned int offset, unsigned int val)
{
	struct regmap *m = gnss_pmu_regmap();

	return m ? regmap_write(m, offset, val) : -ENODEV;
}

int exynos_pmu_update(unsigned int offset, unsigned int mask, unsigned int val)
{
	struct regmap *m = gnss_pmu_regmap();

	return m ? regmap_update_bits(m, offset, mask, val) : -ENODEV;
}

static int pmu_wait(unsigned int offset, unsigned int mask, unsigned int expected)
{
	struct regmap *m = gnss_pmu_regmap();
	unsigned int val = 0;

	if (!m)
		return -ENODEV;

	return regmap_read_poll_timeout(m, offset, val,
					(val & mask) == expected, 100, 100000);
}

int cal_gnss_status(void)
{
	unsigned int val = 0;

	if (exynos_pmu_read(RESET_SEQUENCER_STATUS, &val))
		return 0;

	return ((val >> 4) & 0x7) == 0x5 ? 1 : 0;
}

int cal_gnss_init(void)
{
	int ret;

	exynos_pmu_update(GNSS_CTRL_NS, BIT(18), BIT(18));
	exynos_pmu_update(GNSS_CTRL_S, BIT(0), BIT(0));
	ret = pmu_wait(RESET_SEQUENCER_STATUS, 0x7 << 4, 0x5 << 4);
	if (ret)
		pr_err("gnss_if: RESET_SEQUENCER_STATUS timeout\n");
	ret = pmu_wait(PMU_SHARED_PWR_REQ_GNSS_STAT, BIT(0), BIT(0));
	if (ret)
		pr_err("gnss_if: PMU_SHARED_PWR_REQ_GNSS_STAT timeout\n");
	exynos_pmu_update(GNSS_CTRL_NS, BIT(20), 0);
	exynos_pmu_update(GNSS_CTRL_NS, BIT(18), 0);
	return ret;
}

int cal_gnss_reset_assert(void)
{
	exynos_pmu_update(GNSS_CTRL_NS, BIT(20), BIT(20));
	exynos_pmu_update(GNSS_CTRL_NS, BIT(18), BIT(18));
	pmu_wait(EXT_REGULATOR_CON_STATUS, BIT(0), BIT(0));
	exynos_pmu_update(CENTRAL_SEQ_GNSS_CFG, BIT(16), 0);
	exynos_pmu_update(RESET_AHEAD_GNSS_SYS_PWR_REG, 0x3, 0);
	exynos_pmu_update(CLEANY_BUS_GNSS_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(LOGIC_RESET_GNSS_SYS_PWR_REG, 0x3, 0);
	exynos_pmu_update(TCXO_GATE_GNSS_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(GNSS_DISABLE_ISO_SYS_PWR_REG, BIT(0), BIT(0));
	exynos_pmu_update(GNSS_RESET_ISO_SYS_PWR_REG, BIT(0), 0);
	exynos_pmu_update(GNSS_CTRL_NS, BIT(0), BIT(0));
	return pmu_wait(CENTRAL_SEQ_GNSS_STAT, GENMASK(23, 16), 0x80 << 16);
}

int cal_gnss_reset_release(void)
{
	int ret;

	exynos_pmu_update(GNSS_CTRL_NS, BIT(18), BIT(18));
	exynos_pmu_update(GNSS_CTRL_NS, BIT(20), BIT(20));
	exynos_pmu_update(GNSS_CTRL_NS, BIT(16), BIT(16));
	exynos_pmu_update(GNSS_CTRL_NS, BIT(0), 0);
	ret = pmu_wait(CENTRAL_SEQ_GNSS_STAT, GENMASK(23, 16), 0);
	if (ret)
		return ret;
	ret = pmu_wait(PMU_SHARED_PWR_REQ_GNSS_STAT, BIT(0), BIT(0));
	if (ret)
		return ret;
	exynos_pmu_update(CLEANY_BUS_GNSS_CFG, BIT(0), BIT(0));
	ret = pmu_wait(CLEANY_BUS_GNSS_STAT, GENMASK(17, 16), 0);
	exynos_pmu_update(GNSS_CTRL_NS, BIT(16), 0);
	exynos_pmu_update(GNSS_CTRL_NS, BIT(20), 0);
	exynos_pmu_update(GNSS_CTRL_NS, BIT(18), 0);
	return ret;
}

int cal_gnss_reset_req_clear(void)
{
	return exynos_pmu_update(GNSS_CTRL_NS, BIT(8), BIT(8));
}
