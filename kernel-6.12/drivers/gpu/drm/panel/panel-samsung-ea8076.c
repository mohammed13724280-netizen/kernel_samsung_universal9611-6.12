// SPDX-License-Identifier: GPL-2.0-only

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#include <video/mipi_display.h>

struct ea8076_panel {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator_bulk_data supplies[2];
	struct gpio_descs *enable_gpios;
	struct gpio_desc *reset_gpio;
	bool handoff;
	bool enabled;
};

static inline struct ea8076_panel *to_ea8076_panel(struct drm_panel *panel)
{
	return container_of(panel, struct ea8076_panel, panel);
}

static void ea8076_reset(struct ea8076_panel *ctx)
{
	if (!ctx->reset_gpio)
		return;

	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(5000, 6000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(5000, 6000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
}

static int ea8076_dcs_write(struct mipi_dsi_device *dsi, const void *data,
			    size_t len)
{
	ssize_t ret;

	ret = mipi_dsi_dcs_write_buffer(dsi, data, len);
	return ret < 0 ? ret : 0;
}

#define ea8076_dcs_write_seq(dsi, seq...)				\
	({								\
		static const u8 d[] = { seq };				\
		ea8076_dcs_write(dsi, d, ARRAY_SIZE(d));		\
	})

static int ea8076_init_sequence(struct ea8076_panel *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	int ret;

	ret = ea8076_dcs_write_seq(dsi, MIPI_DCS_EXIT_SLEEP_MODE);
	if (ret)
		return ret;
	usleep_range(10000, 11000);

	{
		u8 id[3] = { 0 };
		int id_ret = mipi_dsi_dcs_read(dsi, MIPI_DCS_GET_DISPLAY_ID,
					       id, sizeof(id));
		dev_info(&dsi->dev, "ea8076 id=%*ph (ret=%d)\n",
			 (int)sizeof(id), id, id_ret);
	}

	ret = ea8076_dcs_write_seq(dsi, 0xf0, 0x5a, 0x5a);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xfc, 0x5a, 0x5a);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, 0x2b, 0x00, 0x00, 0x09, 0x23);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, 0xe9, 0x11, 0x55, 0x98, 0x96, 0x80,
				   0xb2, 0x41, 0xc3, 0x00, 0x1a, 0xb8);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xe1, 0x00, 0x00, 0x02, 0x10, 0x10,
				   0x10, 0x00, 0x00, 0x20, 0x00, 0x00, 0x01,
				   0x19);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xe0, 0x01);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xd5, 0x83, 0xff, 0x5c, 0x44, 0x89,
				   0x89, 0x00, 0x00, 0x00, 0x00, 0x00);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xd4, 0x8b, 0xe3);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xe3, 0x57, 0x12);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, 0xb0, 0xdb);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xb9, 0x41, 0xfe, 0x20);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, 0xfc, 0xa5, 0xa5);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, MIPI_DCS_WRITE_CONTROL_DISPLAY, 0x20);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0x55, 0x00);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, MIPI_DCS_SET_DISPLAY_BRIGHTNESS,
				   0x01, 0xbd);
	if (ret)
		return ret;

	ret = ea8076_dcs_write_seq(dsi, MIPI_DCS_SET_TEAR_ON, 0x00, 0x00);
	if (ret)
		return ret;
	ret = ea8076_dcs_write_seq(dsi, 0xf0, 0xa5, 0xa5);
	if (ret)
		return ret;

	msleep(110);

	{
		u8 pwr = 0;
		int pwr_ret = mipi_dsi_dcs_read(dsi, MIPI_DCS_GET_POWER_MODE,
						&pwr, sizeof(pwr));
		dev_info(&dsi->dev, "ea8076 pwr=0x%02x (ret=%d)\n",
			 pwr, pwr_ret);
	}

	return 0;
}

static void ea8076_set_enable_gpios(struct ea8076_panel *ctx, int value)
{
	unsigned int i;

	if (!ctx->enable_gpios)
		return;

	for (i = 0; i < ctx->enable_gpios->ndescs; i++)
		gpiod_set_value_cansleep(ctx->enable_gpios->desc[i], value);
}

static int ea8076_prepare(struct drm_panel *panel)
{
	struct ea8076_panel *ctx = to_ea8076_panel(panel);
	int ret;

	ret = regulator_bulk_enable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	if (ret)
		return ret;

	if (ctx->handoff) {
		ctx->handoff = false;
		return 0;
	}

	if (ctx->enable_gpios) {
		unsigned int i;

		for (i = 0; i < ctx->enable_gpios->ndescs; i++) {
			gpiod_set_value_cansleep(ctx->enable_gpios->desc[i], 1);
			if (i == 0)
				usleep_range(1000, 1500);
		}
		usleep_range(10000, 11000);
	}

	ea8076_reset(ctx);

	ret = ea8076_init_sequence(ctx);
	if (ret) {
		dev_err(&ctx->dsi->dev, "ea8076 init sequence failed: %d\n", ret);
		ea8076_set_enable_gpios(ctx, 0);
		regulator_bulk_disable(ARRAY_SIZE(ctx->supplies),
				       ctx->supplies);
		return ret;
	}

	return 0;
}

static int ea8076_enable(struct drm_panel *panel)
{
	struct ea8076_panel *ctx = to_ea8076_panel(panel);
	int ret;

	ret = ea8076_dcs_write_seq(ctx->dsi, MIPI_DCS_SET_DISPLAY_ON);
	if (!ret)
		ctx->enabled = true;
	return ret;
}

static int ea8076_disable(struct drm_panel *panel)
{
	struct ea8076_panel *ctx = to_ea8076_panel(panel);
	int ret;

	ctx->handoff = false;
	ctx->enabled = false;
	ret = ea8076_dcs_write_seq(ctx->dsi, MIPI_DCS_SET_DISPLAY_OFF);
	if (ret)
		return ret;
	msleep(20);
	ret = ea8076_dcs_write_seq(ctx->dsi, MIPI_DCS_ENTER_SLEEP_MODE);
	if (ret)
		return ret;
	msleep(120);
	return 0;
}

static int ea8076_unprepare(struct drm_panel *panel)
{
	struct ea8076_panel *ctx = to_ea8076_panel(panel);

	ctx->handoff = false;
	ctx->enabled = false;
	if (ctx->reset_gpio) {
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		usleep_range(10000, 11000);
	}

	if (ctx->enable_gpios) {
		unsigned int i;

		for (i = 0; i < ctx->enable_gpios->ndescs; i++) {
			gpiod_set_value_cansleep(ctx->enable_gpios->desc[i], 0);
			usleep_range(5000, 6000);
		}
	}
	regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	return 0;
}

static const struct drm_display_mode ea8076_m31_mode = {
	.clock = (1080 + 2 + 2 + 2) * (2340 + 15 + 3 + 1) * 60 / 1000,
	.hdisplay = 1080,
	.hsync_start = 1080 + 2,
	.hsync_end = 1080 + 2 + 2,
	.htotal = 1080 + 2 + 2 + 2,
	.vdisplay = 2340,
	.vsync_start = 2340 + 15,
	.vsync_end = 2340 + 15 + 3,
	.vtotal = 2340 + 15 + 3 + 1,
	.width_mm = 68,
	.height_mm = 147,
};

static int ea8076_get_modes(struct drm_panel *panel,
			    struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &ea8076_m31_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = ea8076_m31_mode.width_mm;
	connector->display_info.height_mm = ea8076_m31_mode.height_mm;

	return 1;
}

static const struct drm_panel_funcs ea8076_panel_funcs = {
	.prepare = ea8076_prepare,
	.enable = ea8076_enable,
	.disable = ea8076_disable,
	.unprepare = ea8076_unprepare,
	.get_modes = ea8076_get_modes,
};

static const u16 ea8076_m31_brightness_table[256] = {
	   3,    6,    9,   12,   15,   18,   21,   24,   27,   30,
	  33,   36,   39,   42,   45,   48,   53,   56,   60,   63,
	  67,   70,   74,   77,   81,   84,   88,   91,   95,   98,
	 102,  105,  109,  112,  116,  120,  123,  127,  130,  134,
	 137,  141,  144,  148,  151,  155,  158,  162,  165,  169,
	 172,  176,  179,  183,  186,  190,  193,  197,  200,  204,
	 207,  211,  214,  218,  221,  225,  228,  232,  235,  239,
	 242,  246,  249,  253,  257,  260,  264,  267,  271,  274,
	 278,  281,  285,  288,  292,  295,  299,  302,  306,  309,
	 313,  316,  320,  323,  327,  330,  334,  337,  341,  344,
	 348,  351,  355,  358,  362,  365,  369,  372,  376,  379,
	 383,  387,  390,  394,  397,  401,  404,  408,  411,  415,
	 418,  422,  425,  429,  432,  436,  439,  443,  445,  451,
	 456,  460,  465,  470,  474,  479,  483,  488,  492,  497,
	 500,  506,  510,  515,  520,  524,  529,  533,  538,  542,
	 547,  551,  556,  561,  565,  570,  574,  579,  583,  588,
	 592,  597,  601,  606,  611,  615,  620,  624,  629,  633,
	 638,  642,  647,  652,  656,  661,  665,  670,  674,  679,
	 683,  688,  693,  697,  702,  706,  711,  715,  720,  724,
	 729,  733,  738,  743,  747,  752,  756,  761,  765,  770,
	 774,  779,  784,  788,  793,  797,  802,  806,  811,  815,
	 820,  825,  829,  834,  838,  843,  847,  852,  856,  861,
	 865,  870,  875,  879,  884,  888,  893,  897,  902,  906,
	 911,  916,  920,  925,  929,  934,  938,  943,  947,  952,
	 956,  961,  966,  970,  975,  979,  984,  988,  993,  997,
	1002, 1007, 1011, 1016, 1020, 1023,
};

static int ea8076_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	struct ea8076_panel *ctx = mipi_dsi_get_drvdata(dsi);
	u16 level = bl->props.brightness;
	u16 val;
	u8 payload[3];

	if (!ctx || !ctx->enabled)
		return 0;

	if (backlight_is_blank(bl)) {
		val = 0;
	} else {
		if (level > 255)
			level = 255;
		val = ea8076_m31_brightness_table[level];
	}

	payload[0] = MIPI_DCS_SET_DISPLAY_BRIGHTNESS;
	payload[1] = (val >> 8) & 0x03;
	payload[2] = val & 0xff;

	return ea8076_dcs_write(dsi, payload, sizeof(payload));
}

static const struct backlight_ops ea8076_bl_ops = {
	.update_status = ea8076_bl_update_status,
};

static int ea8076_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct ea8076_panel *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	drm_panel_init(&ctx->panel, dev, &ea8076_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);

	ctx->supplies[0].supply = "vddi";
	ctx->supplies[1].supply = "vci";
	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(ctx->supplies),
				      ctx->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get regulators\n");

	ctx->enable_gpios = devm_gpiod_get_array_optional(dev, "enable",
							  GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->enable_gpios))
		return dev_err_probe(dev, PTR_ERR(ctx->enable_gpios),
				     "failed to get enable-gpios\n");

	ctx->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "failed to get reset-gpios\n");

	ctx->dsi = dsi;
	ctx->handoff = true;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_NO_EOT_PACKET;

	ctx->panel.prepare_prev_first = true;
	ctx->panel.backlight = devm_backlight_device_register(dev, "panel",
							      dev, dsi,
							      &ea8076_bl_ops,
							      NULL);
	if (IS_ERR(ctx->panel.backlight))
		return dev_err_probe(dev, PTR_ERR(ctx->panel.backlight),
				     "failed to register backlight\n");
	ctx->panel.backlight->props.max_brightness = 255;
	ctx->panel.backlight->props.brightness = 128;

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "failed to attach dsi\n");
	}

	return 0;
}

static void ea8076_remove(struct mipi_dsi_device *dsi)
{
	struct ea8076_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id ea8076_of_match[] = {
	{ .compatible = "samsung,ea8076" },
	{  }
};
MODULE_DEVICE_TABLE(of, ea8076_of_match);

static struct mipi_dsi_driver ea8076_driver = {
	.probe = ea8076_probe,
	.remove = ea8076_remove,
	.driver = {
		.name = "panel-samsung-ea8076",
		.of_match_table = ea8076_of_match,
	},
};
module_mipi_dsi_driver(ea8076_driver);

MODULE_DESCRIPTION("Samsung EA8076 AMOLED MIPI-DSI panel driver");
MODULE_LICENSE("GPL");
