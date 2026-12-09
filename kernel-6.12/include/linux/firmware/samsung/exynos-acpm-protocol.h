/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright 2020 Samsung Electronics Co., Ltd.
 * Copyright 2020 Google LLC.
 * Copyright 2024 Linaro Ltd.
 */

#ifndef __EXYNOS_ACPM_PROTOCOL_H
#define __EXYNOS_ACPM_PROTOCOL_H

#include <linux/types.h>

struct acpm_handle;
struct device;
struct device_node;

enum acpm_front_mode {
	ACPM_FRONT_REAR_NEXT = 0,
	ACPM_FRONT_VENDOR,
};

struct acpm_xfer {
	const u32 *txd;
	u32 *rxd;
	size_t txlen;
	size_t rxlen;
	unsigned int acpm_chan_id;
	bool no_wait;
	enum acpm_front_mode front_mode;
};

struct acpm_pmic_ops {
	int (*read_reg)(struct acpm_handle *handle, unsigned int acpm_chan_id,
			u8 type, u8 reg, u8 chan, u8 *buf);
	int (*bulk_read)(struct acpm_handle *handle, unsigned int acpm_chan_id,
			 u8 type, u8 reg, u8 chan, u8 count, u8 *buf);
	int (*write_reg)(struct acpm_handle *handle, unsigned int acpm_chan_id,
			 u8 type, u8 reg, u8 chan, u8 value);
	int (*bulk_write)(struct acpm_handle *handle, unsigned int acpm_chan_id,
			  u8 type, u8 reg, u8 chan, u8 count, const u8 *buf);
	int (*update_reg)(struct acpm_handle *handle, unsigned int acpm_chan_id,
			  u8 type, u8 reg, u8 chan, u8 value, u8 mask);
};

struct acpm_ops {
	struct acpm_pmic_ops pmic_ops;
};

struct acpm_handle {
	struct acpm_ops ops;
};

struct acpm_handle *devm_acpm_get_by_node(struct device *dev,
					  struct device_node *np);
int acpm_do_xfer(struct acpm_handle *handle, const struct acpm_xfer *xfer);
int acpm_do_cmd(struct acpm_handle *handle, unsigned int acpm_chan_id,
		u32 *cmd, unsigned int words);
void exynos_acpm_dump_logs(void);

#endif
