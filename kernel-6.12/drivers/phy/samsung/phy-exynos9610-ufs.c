// SPDX-License-Identifier: GPL-2.0-only

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/iopoll.h>

#include "phy-samsung-ufs.h"

#define EXYNOS9610_EMBEDDED_COMBO_PHY_ISOL	0x724
#define EXYNOS9610_PHY_TRSV_CH_OFFSET		0x140

#define EXYNOS9610_COMN_CFG(o, v) {		\
	.off_0 = (o),				\
	.off_1 = 0,				\
	.val = (v),				\
	.desc = PWR_MODE_ANY,			\
	.id = PHY_COMN_BLK,			\
}

#define EXYNOS9610_TRSV_CFG(o, v) {		\
	.off_0 = (o),				\
	.off_1 = (o) + EXYNOS9610_PHY_TRSV_CH_OFFSET, \
	.val = (v),				\
	.desc = PWR_MODE_ANY,			\
	.id = PHY_TRSV_BLK,			\
}

static const struct samsung_ufs_phy_cfg exynos9610_pre_init_cfg[] = {
	EXYNOS9610_COMN_CFG(0x08c, 0x80),
	EXYNOS9610_COMN_CFG(0x074, 0x10),
	EXYNOS9610_TRSV_CFG(0x110, 0xb5),
	EXYNOS9610_TRSV_CFG(0x134, 0x43),
	EXYNOS9610_TRSV_CFG(0x16c, 0x20),
	EXYNOS9610_TRSV_CFG(0x178, 0xc0),
	EXYNOS9610_TRSV_CFG(0x1b0, 0x94),
	EXYNOS9610_TRSV_CFG(0x0e0, 0x12),
	EXYNOS9610_TRSV_CFG(0x164, 0x58),
	EXYNOS9610_COMN_CFG(0x08c, 0xc0),
	EXYNOS9610_COMN_CFG(0x08c, 0x00),
	END_UFS_PHY_CFG,
};

static const struct samsung_ufs_phy_cfg exynos9610_pre_pwr_hs_cfg[] = {
	EXYNOS9610_TRSV_CFG(0x0c8, 0xbc),
	EXYNOS9610_TRSV_CFG(0x0f0, 0x7f),
	EXYNOS9610_TRSV_CFG(0x120, 0xc0),
	EXYNOS9610_TRSV_CFG(0x128, 0x00),
	EXYNOS9610_TRSV_CFG(0x12c, 0x00),
	EXYNOS9610_TRSV_CFG(0x134, 0x63),
	END_UFS_PHY_CFG,
};

static const struct samsung_ufs_phy_cfg *exynos9610_ufs_phy_cfgs[CFG_TAG_MAX] = {
	[CFG_PRE_INIT] = exynos9610_pre_init_cfg,
	[CFG_PRE_PWR_HS] = exynos9610_pre_pwr_hs_cfg,
};

static const char * const exynos9610_ufs_phy_clks[] = {
	"ref_clk",
};

static int exynos9610_ufs_phy_wait(struct phy *phy, u8 lane)
{
	udelay(300);

	return 0;
}

static int exynos9610_ufs_phy_wait_cdr(struct phy *phy, u8 lane)
{
	struct samsung_ufs_phy *ufs_phy = get_samsung_ufs_phy(phy);
	unsigned int val;
	int err;

	err = readl_poll_timeout(ufs_phy->reg_pma + 0x1fc, val,
				 (val & 0x40) == 0x40, 10, 100000);
	if (err)
		dev_err(ufs_phy->dev,
			"failed to get phy cdr afc lock acquisition %d\n", err);

	return err;
}

const struct samsung_ufs_phy_drvdata exynos9610_ufs_phy = {
	.cfgs = exynos9610_ufs_phy_cfgs,
	.isol = {
		.offset = EXYNOS9610_EMBEDDED_COMBO_PHY_ISOL,
		.mask = 0x1,
		.en = 0x1,
	},
	.clk_list = exynos9610_ufs_phy_clks,
	.num_clks = ARRAY_SIZE(exynos9610_ufs_phy_clks),
	.cdr_lock_status_offset = 0x1fc,
	.wait_for_cal = exynos9610_ufs_phy_wait,
	.wait_for_cdr = exynos9610_ufs_phy_wait_cdr,
};
