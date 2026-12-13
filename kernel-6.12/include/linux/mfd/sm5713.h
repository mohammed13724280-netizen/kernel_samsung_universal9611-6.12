/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __LINUX_MFD_SM5713_H
#define __LINUX_MFD_SM5713_H

#include <linux/types.h>

#define SM5713_CHG_REG_FLED1CNTL1	0x41
#define SM5713_CHG_REG_FLED1CNTL2	0x42
#define SM5713_CHG_REG_FLED2CNTL1	0x43
#define SM5713_CHG_REG_FLED2CNTL2	0x44
#define SM5713_CHG_REG_FLED3CNTL	0x45

enum {
	SM5713_FLED_MODE_OFF = 1,
	SM5713_FLED_MODE_MAIN_FLASH,
	SM5713_FLED_MODE_TORCH_FLASH,
	SM5713_FLED_MODE_PREPARE_FLASH,
	SM5713_FLED_MODE_CLOSE_FLASH,
	SM5713_FLED_MODE_PRE_FLASH,
};

enum {
	SM5713_FLED_INDEX_1 = 0,
	SM5713_FLED_INDEX_2 = 1,
	SM5713_FLED_INDEX_3 = 2,
	SM5713_FLED_MAX_NUM,
};

int sm5713_chg_regmap_update(u8 reg, u8 val, u8 mask);
int sm5713_chg_set_fled_boost(bool enable);
int32_t sm5713_fled_mode_ctrl(u8 fled_index, int state);

#endif /* __LINUX_MFD_SM5713_H */
