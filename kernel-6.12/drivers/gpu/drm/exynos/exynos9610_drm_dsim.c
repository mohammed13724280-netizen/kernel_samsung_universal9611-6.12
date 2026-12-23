// SPDX-License-Identifier: GPL-2.0-only

#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/component.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>

#include <drm/drm_atomic_helper.h>
#include <drm/drm_bridge.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_of.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>
#include <video/mipi_display.h>

#include "exynos_drm_crtc.h"
#include "exynos_drm_drv.h"

#define DSIM_VERSION				0x0000
#define DSIM_SWRST				0x0004
#define DSIM_DPHY_RST				BIT(16)
#define DSIM_SWRST_FUNCRST			BIT(8)
#define DSIM_SWRST_RESET			BIT(0)
#define DSIM_LINK_STATUS0			0x0008
#define DSIM_LINK_STATUS1			0x000c
#define DSIM_LINK_STATUS3			0x0014
#define DSIM_LINK_STATUS3_PLL_STABLE		BIT(0)
#define DSIM_MIPI_STATUS			0x0018
#define DSIM_DPHY_STATUS			0x001c
#define DSIM_DPHY_STATUS_TX_READY_HS_CLK	BIT(10)
#define DSIM_CLK_CTRL				0x0020
#define DSIM_CLK_CTRL_CLOCK_SEL			BIT(26)
#define DSIM_CLK_CTRL_CLKLANE_ONOFF		BIT(24)
#define DSIM_CLK_CTRL_TX_REQUEST_HSCLK		BIT(20)
#define DSIM_CLK_CTRL_WORDCLK_EN		BIT(17)
#define DSIM_CLK_CTRL_ESCCLK_EN			BIT(16)
#define DSIM_DESKEW_CTRL			0x0024
#define DSIM_TIMEOUT				0x0028
#define DSIM_ESCMODE				0x002c
#define DSIM_ESCMODE_CMD_LPDT			BIT(7)
#define DSIM_NUM_OF_TRANSFER			0x0030
#define DSIM_UNDERRUN_CTRL			0x0034
#define DSIM_THRESHOLD				0x0038
#define DSIM_RESOL				0x003c
#define DSIM_VPORCH				0x0040
#define DSIM_HPORCH				0x0044
#define DSIM_SYNC				0x0048
#define DSIM_CONFIG				0x004c
#define DSIM_INTSRC				0x0050
#define DSIM_INTSRC_PLL_STABLE			BIT(31)
#define DSIM_INTSRC_SW_RST_RELEASE		BIT(30)
#define DSIM_INTSRC_SFR_PL_FIFO_EMPTY		BIT(29)
#define DSIM_INTSRC_SFR_PH_FIFO_EMPTY		BIT(28)
#define DSIM_INTSRC_FRAME_DONE			BIT(24)
#define DSIM_INTSRC_INVALID_SFR_VALUE		BIT(23)
#define DSIM_INTSRC_UNDER_RUN			BIT(19)
#define DSIM_INTSRC_RX_DATA_DONE		BIT(18)
#define DSIM_INTSRC_ERR_RX_ECC			BIT(15)
#define DSIM_INTSRC_VT_STATUS			BIT(13)
#define DSIM_INTMSK				0x0054
#define DSIM_INT_ENABLE_MASK						\
	(DSIM_INTSRC_INVALID_SFR_VALUE | DSIM_INTSRC_UNDER_RUN |	\
	 DSIM_INTSRC_RX_DATA_DONE | DSIM_INTSRC_ERR_RX_ECC)
#define DSIM_PKTHDR				0x0058
#define DSIM_PAYLOAD				0x005c
#define DSIM_RXFIFO				0x0060
#define DSIM_SFR_CTRL				0x0064
#define DSIM_FIFOCTRL				0x0068
#define DSIM_FIFOCTRL_EMPTY_RX			BIT(12)
#define DSIM_FIFOCTRL_FULL_PH_SFR		BIT(11)
#define DSIM_FIFOCTRL_EMPTY_PH_SFR		BIT(10)
#define DSIM_FIFOCTRL_FULL_PL_SFR		BIT(9)
#define DSIM_FIFOCTRL_EMPTY_PL_SFR		BIT(8)
#define DSIM_LP_SCATTER				0x006c
#define DSIM_S3D_CTRL				0x0070
#define DSIM_CPRS_CTRL				0x0074
#define DSIM_SLICE01				0x0078
#define DSIM_SLICE23				0x007c
#define DSIM_CMD_CONFIG				0x0080
#define DSIM_CMD_TE_CTRL0			0x0084
#define DSIM_CMD_TE_CTRL1			0x0088
#define DSIM_VIDEO_TIMER			0x0090
#define DSIM_BIST_CTRL0				0x0094
#define DSIM_BIST_CTRL1				0x0098
#define DSIM_CSIS_LB				0x009c
#define DSIM_PLLCTRL				0x00a0
#define DSIM_PLLCTRL_PLL_EN			BIT(23)
#define DSIM_PLL_CTRL1				0x00a4
#define DSIM_PLL_CTRL2				0x00a8
#define DSIM_PLLTMR				0x00ac
#define DSIM_PHYCTRL_B1				0x00b0
#define DSIM_PHYCTRL_B2				0x00b4
#define DSIM_PHYCTRL_B3				0x00b8
#define DSIM_PHYCTRL_B4				0x00bc
#define DSIM_PHYCTRL_M1				0x00c0
#define DSIM_PHYCTRL_M2				0x00c4
#define DSIM_PHYCTRL_M3				0x00c8
#define DSIM_PHYCTRL_M4				0x00cc
#define DSIM_PHY_TIMING				0x00d0
#define DSIM_PHY_TIMING1			0x00d4
#define DSIM_PHY_TIMING2			0x00d8

#define DSIM_PMU_PHY_ISOL_OFFSET		0x070c
#define DISP_DPU_MIPI_PHY_CON			0x0008
#define M_RESETN_M4S4_TOP_MASK			BIT(0)
#define SEL_RESET_DPHY_MASK			BIT(4)

struct exynos9610_dsim {
	struct drm_encoder encoder;
	struct drm_bridge bridge;
	struct mipi_dsi_host dsi_host;
	struct device *dev;
	struct drm_bridge *out_bridge;
	void __iomem *regs;
	struct regmap *pmu;
	struct regmap *disp_ss;
	struct phy *phy;
	struct clk *aclk;
	int irq;
	struct mutex cmd_lock;
	struct completion ph_wr_comp;
	struct completion rd_comp;
	u32 lanes;
	enum mipi_dsi_pixel_format format;
	unsigned long mode_flags;
	bool enabled;
	bool phy_powered;
	bool state_saved;
	u32 saved_phy_con;
	u32 saved_swrst;
	u32 saved_clk_ctrl;
	u32 saved_deskew_ctrl;
	u32 saved_timeout;
	u32 saved_escmode;
	u32 saved_num_of_transfer;
	u32 saved_underrun_ctrl;
	u32 saved_threshold;
	u32 saved_resol;
	u32 saved_vporch;
	u32 saved_hporch;
	u32 saved_sync;
	u32 saved_config;
	u32 saved_sfr_ctrl;
	u32 saved_lp_scatter;
	u32 saved_s3d_ctrl;
	u32 saved_cprs_ctrl;
	u32 saved_slice01;
	u32 saved_slice23;
	u32 saved_cmd_config;
	u32 saved_cmd_te_ctrl0;
	u32 saved_cmd_te_ctrl1;
	u32 saved_video_timer;
	u32 saved_bist_ctrl0;
	u32 saved_bist_ctrl1;
	u32 saved_csis_lb;
	u32 saved_pllctrl;
	u32 saved_pll_ctrl1;
	u32 saved_pll_ctrl2;
	u32 saved_plltmr;
	u32 saved_phyctrl_b[4];
	u32 saved_phyctrl_m[4];
	u32 saved_phy_timing[3];
};

static inline struct exynos9610_dsim *
bridge_to_dsim(struct drm_bridge *bridge)
{
	return container_of(bridge, struct exynos9610_dsim, bridge);
}

static inline struct exynos9610_dsim *
host_to_dsim(struct mipi_dsi_host *host)
{
	return container_of(host, struct exynos9610_dsim, dsi_host);
}

static int exynos9610_dsim_wait_ph_empty(struct exynos9610_dsim *dsim)
{
	u32 val;

	return readl_poll_timeout(dsim->regs + DSIM_FIFOCTRL, val,
				  val & DSIM_FIFOCTRL_EMPTY_PH_SFR,
				  50, 50000);
}

static int exynos9610_dsim_wait_pl_empty(struct exynos9610_dsim *dsim)
{
	u32 val;

	return readl_poll_timeout(dsim->regs + DSIM_FIFOCTRL, val,
				  val & DSIM_FIFOCTRL_EMPTY_PL_SFR,
				  50, 50000);
}

static void exynos9610_dsim_enable_hs_clk(struct exynos9610_dsim *dsim)
{
	u32 clk_ctrl, val;
	int ret;

	clk_ctrl = readl(dsim->regs + DSIM_CLK_CTRL);
	if (clk_ctrl & DSIM_CLK_CTRL_TX_REQUEST_HSCLK)
		return;

	clk_ctrl |= DSIM_CLK_CTRL_ESCCLK_EN | DSIM_CLK_CTRL_WORDCLK_EN |
		    DSIM_CLK_CTRL_TX_REQUEST_HSCLK |
		    (dsim->saved_clk_ctrl & DSIM_CLK_CTRL_CLKLANE_ONOFF);
	writel(clk_ctrl, dsim->regs + DSIM_CLK_CTRL);

	ret = readl_poll_timeout_atomic(dsim->regs + DSIM_DPHY_STATUS, val,
					val & DSIM_DPHY_STATUS_TX_READY_HS_CLK,
					10, 10000);
	if (ret)
		dev_err(dsim->dev, "DSIM HS clk ready timeout (dphy=0x%x)\n", val);
}

static ssize_t exynos9610_dsim_transfer(struct mipi_dsi_host *host,
					const struct mipi_dsi_msg *msg)
{
	struct exynos9610_dsim *dsim = host_to_dsim(host);
	struct mipi_dsi_packet packet;
	u32 esc, hdr;
	ssize_t ret;
	int i;

	ret = mipi_dsi_create_packet(&packet, msg);
	if (ret)
		return ret;

	mutex_lock(&dsim->cmd_lock);

	if (!dsim->enabled) {
		ret = -ENODEV;
		goto out_unlock;
	}

	if (!(msg->flags & MIPI_DSI_MSG_USE_LPM))
		exynos9610_dsim_enable_hs_clk(dsim);

	esc = readl(dsim->regs + DSIM_ESCMODE);
	if (msg->flags & MIPI_DSI_MSG_USE_LPM)
		esc |= DSIM_ESCMODE_CMD_LPDT;
	else
		esc &= ~DSIM_ESCMODE_CMD_LPDT;
	writel(esc, dsim->regs + DSIM_ESCMODE);

	if (msg->rx_len && msg->rx_buf) {
		int drain = 32;

		while (drain-- > 0 &&
		       !(readl(dsim->regs + DSIM_FIFOCTRL) &
			 DSIM_FIFOCTRL_EMPTY_RX))
			readl(dsim->regs + DSIM_RXFIFO);
		if (drain < 0)
			dev_warn_ratelimited(dsim->dev,
					     "DSIM RX FIFO did not empty before transfer\n");
	}

	if (msg->rx_len && msg->rx_buf &&
	    msg->type != MIPI_DSI_SET_MAXIMUM_RETURN_PACKET_SIZE) {
		u32 mrps_hdr = MIPI_DSI_SET_MAXIMUM_RETURN_PACKET_SIZE |
			       ((msg->rx_len & 0xff) << 8) |
			       (((msg->rx_len >> 8) & 0xff) << 16);

		writel(DSIM_INTSRC_SFR_PH_FIFO_EMPTY,
		       dsim->regs + DSIM_INTSRC);
		writel(mrps_hdr, dsim->regs + DSIM_PKTHDR);
		ret = exynos9610_dsim_wait_ph_empty(dsim);
		if (ret)
			goto out_unlock;
	}

	if (msg->rx_len && msg->rx_buf)
		reinit_completion(&dsim->rd_comp);

	writel(DSIM_INTSRC_SFR_PH_FIFO_EMPTY | DSIM_INTSRC_SFR_PL_FIFO_EMPTY |
	       DSIM_INTSRC_RX_DATA_DONE | DSIM_INTSRC_ERR_RX_ECC,
	       dsim->regs + DSIM_INTSRC);

	for (i = 0; i < packet.payload_length; i += 4) {
		u32 word = 0;
		size_t copy = min_t(size_t, 4, packet.payload_length - i);

		memcpy(&word, packet.payload + i, copy);
		writel(word, dsim->regs + DSIM_PAYLOAD);
	}

	hdr = packet.header[0] | (packet.header[1] << 8) |
	      (packet.header[2] << 16);
	if (msg->rx_len && msg->rx_buf)
		hdr |= BIT(24);
	writel(hdr, dsim->regs + DSIM_PKTHDR);

	ret = exynos9610_dsim_wait_ph_empty(dsim);
	if (ret)
		goto out_unlock;
	if (packet.payload_length) {
		ret = exynos9610_dsim_wait_pl_empty(dsim);
		if (ret)
			goto out_unlock;
	}

	if (msg->rx_len && msg->rx_buf) {
		u8 *rx = msg->rx_buf;
		u32 status;
		size_t pos = 0;

		if (dsim->irq > 0) {
			if (!wait_for_completion_timeout(&dsim->rd_comp,
							 msecs_to_jiffies(100))) {
				ret = -ETIMEDOUT;
				goto out_unlock;
			}
		} else {
			ret = readl_poll_timeout(dsim->regs + DSIM_INTSRC, status,
						 status & DSIM_INTSRC_RX_DATA_DONE,
						 50, 50000);
			if (ret)
				goto out_unlock;
		}

		if (!(readl(dsim->regs + DSIM_FIFOCTRL) &
		      DSIM_FIFOCTRL_EMPTY_RX)) {
			u32 hdr_rx = readl(dsim->regs + DSIM_RXFIFO);
			int eotp_skip = 4;

			while ((hdr_rx & 0x3f) == MIPI_DSI_RX_END_OF_TRANSMISSION &&
			       eotp_skip-- > 0 &&
			       !(readl(dsim->regs + DSIM_FIFOCTRL) &
				 DSIM_FIFOCTRL_EMPTY_RX))
				hdr_rx = readl(dsim->regs + DSIM_RXFIFO);

			if ((hdr_rx & 0x3f) == MIPI_DSI_RX_GENERIC_SHORT_READ_RESPONSE_1BYTE ||
			    (hdr_rx & 0x3f) == MIPI_DSI_RX_DCS_SHORT_READ_RESPONSE_1BYTE) {
				rx[0] = (hdr_rx >> 8) & 0xff;
				ret = 1;
				goto out_unlock;
			}
			if ((hdr_rx & 0x3f) == MIPI_DSI_RX_GENERIC_SHORT_READ_RESPONSE_2BYTE ||
			    (hdr_rx & 0x3f) == MIPI_DSI_RX_DCS_SHORT_READ_RESPONSE_2BYTE) {
				rx[0] = (hdr_rx >> 8) & 0xff;
				if (msg->rx_len > 1)
					rx[1] = (hdr_rx >> 16) & 0xff;
				ret = min_t(size_t, msg->rx_len, 2);
				goto out_unlock;
			}
			if ((hdr_rx & 0x3f) == MIPI_DSI_RX_ACKNOWLEDGE_AND_ERROR_REPORT) {
				dev_warn(dsim->dev, "DSI RX ack/err report: 0x%08x\n",
					 hdr_rx);
				ret = -EPROTO;
				goto out_unlock;
			}
			while (pos < msg->rx_len &&
			       !(readl(dsim->regs + DSIM_FIFOCTRL) &
				 DSIM_FIFOCTRL_EMPTY_RX)) {
				u32 word = readl(dsim->regs + DSIM_RXFIFO);
				size_t copy = min_t(size_t, 4, msg->rx_len - pos);

				memcpy(rx + pos, &word, copy);
				pos += copy;
			}
			if ((hdr_rx & 0x3f) != MIPI_DSI_RX_DCS_LONG_READ_RESPONSE &&
			    (hdr_rx & 0x3f) != MIPI_DSI_RX_GENERIC_LONG_READ_RESPONSE)
				dev_warn(dsim->dev,
					 "DSI RX unexpected hdr=0x%08x len=%zu\n",
					 hdr_rx, pos);
			ret = pos;
			goto out_unlock;
		}
		ret = 0;
		goto out_unlock;
	}

	ret = packet.payload_length;

out_unlock:
	mutex_unlock(&dsim->cmd_lock);
	return ret;
}

static int exynos9610_dsim_host_attach(struct mipi_dsi_host *host,
				       struct mipi_dsi_device *device)
{
	struct exynos9610_dsim *dsim = host_to_dsim(host);
	struct drm_device *drm = dsim->encoder.dev;
	struct exynos_drm_crtc *crtc;

	dsim->out_bridge = devm_drm_of_get_bridge(dsim->dev, dsim->dev->of_node,
						  1, 0);
	if (PTR_ERR(dsim->out_bridge) == -ENODEV) {
		struct device_node *child;
		struct drm_panel *panel;

		for_each_available_child_of_node(dsim->dev->of_node, child) {
			panel = of_drm_find_panel(child);
			if (!IS_ERR(panel)) {
				dsim->out_bridge = devm_drm_panel_bridge_add(dsim->dev, panel);
				of_node_put(child);
				break;
			}
		}
	}
	if (IS_ERR(dsim->out_bridge))
		return PTR_ERR(dsim->out_bridge);

	drm_bridge_attach(&dsim->encoder, &dsim->bridge, NULL, 0);

	mutex_lock(&drm->mode_config.mutex);
	dsim->lanes = device->lanes;
	dsim->format = device->format;
	dsim->mode_flags = device->mode_flags;
	crtc = exynos_drm_crtc_get_by_type(drm, EXYNOS_DISPLAY_TYPE_LCD);
	if (crtc)
		crtc->i80_mode = !(dsim->mode_flags & MIPI_DSI_MODE_VIDEO);
	mutex_unlock(&drm->mode_config.mutex);

	if (drm->mode_config.poll_enabled)
		drm_kms_helper_hotplug_event(drm);

	return 0;
}

static int exynos9610_dsim_host_detach(struct mipi_dsi_host *host,
				       struct mipi_dsi_device *device)
{
	struct exynos9610_dsim *dsim = host_to_dsim(host);
	struct drm_device *drm = dsim->encoder.dev;

	if (drm && drm->mode_config.poll_enabled)
		drm_kms_helper_hotplug_event(drm);

	return 0;
}

static const struct mipi_dsi_host_ops exynos9610_dsim_host_ops = {
	.attach = exynos9610_dsim_host_attach,
	.detach = exynos9610_dsim_host_detach,
	.transfer = exynos9610_dsim_transfer,
};

static int exynos9610_dsim_bridge_attach(struct drm_bridge *bridge,
					 enum drm_bridge_attach_flags flags)
{
	struct exynos9610_dsim *dsim = bridge_to_dsim(bridge);

	return drm_bridge_attach(bridge->encoder, dsim->out_bridge, bridge, flags);
}

static irqreturn_t exynos9610_dsim_irq_handler(int irq, void *dev_id)
{
	struct exynos9610_dsim *dsim = dev_id;
	u32 int_src;

	if (!dsim->enabled)
		return IRQ_HANDLED;

	int_src = readl(dsim->regs + DSIM_INTSRC);
	if (int_src)
		writel(int_src, dsim->regs + DSIM_INTSRC);

	if (int_src & DSIM_INTSRC_SFR_PH_FIFO_EMPTY)
		complete(&dsim->ph_wr_comp);
	if (int_src & DSIM_INTSRC_RX_DATA_DONE)
		complete(&dsim->rd_comp);
	if (int_src & DSIM_INTSRC_UNDER_RUN)
		dev_warn_ratelimited(dsim->dev, "dsim underrun irq (0x%08x)\n",
				     int_src);
	if (int_src & DSIM_INTSRC_ERR_RX_ECC)
		dev_warn_ratelimited(dsim->dev, "dsim RX ECC error (0x%08x)\n",
				     int_src);
	if (int_src & DSIM_INTSRC_INVALID_SFR_VALUE)
		dev_warn_ratelimited(dsim->dev, "dsim invalid SFR (0x%08x)\n",
				     int_src);

	return IRQ_HANDLED;
}

static void exynos9610_dsim_set_int(struct exynos9610_dsim *dsim, bool en)
{
	u32 mask = readl(dsim->regs + DSIM_INTMSK);

	if (en)
		mask &= ~DSIM_INT_ENABLE_MASK;
	else
		mask |= DSIM_INT_ENABLE_MASK;
	writel(mask, dsim->regs + DSIM_INTMSK);
}

static void exynos9610_dsim_save_boot_state(struct exynos9610_dsim *dsim)
{
	int i;

	if (dsim->aclk) {
		int ret = clk_prepare_enable(dsim->aclk);

		if (ret) {
			dev_warn(dsim->dev,
				 "failed to enable aclk for boot state save: %d\n",
				 ret);
			return;
		}
	}

	if (dsim->disp_ss)
		regmap_read(dsim->disp_ss, DISP_DPU_MIPI_PHY_CON,
			    &dsim->saved_phy_con);

	dsim->saved_swrst = readl(dsim->regs + DSIM_SWRST);
	dsim->saved_clk_ctrl = readl(dsim->regs + DSIM_CLK_CTRL);
	dsim->saved_deskew_ctrl = readl(dsim->regs + DSIM_DESKEW_CTRL);
	dsim->saved_timeout = readl(dsim->regs + DSIM_TIMEOUT);
	dsim->saved_escmode = readl(dsim->regs + DSIM_ESCMODE);
	dsim->saved_num_of_transfer = readl(dsim->regs + DSIM_NUM_OF_TRANSFER);
	dsim->saved_underrun_ctrl = readl(dsim->regs + DSIM_UNDERRUN_CTRL);
	dsim->saved_threshold = readl(dsim->regs + DSIM_THRESHOLD);
	dsim->saved_resol = readl(dsim->regs + DSIM_RESOL);
	dsim->saved_vporch = readl(dsim->regs + DSIM_VPORCH);
	dsim->saved_hporch = readl(dsim->regs + DSIM_HPORCH);
	dsim->saved_sync = readl(dsim->regs + DSIM_SYNC);
	dsim->saved_config = readl(dsim->regs + DSIM_CONFIG);
	dsim->saved_sfr_ctrl = readl(dsim->regs + DSIM_SFR_CTRL);
	dsim->saved_lp_scatter = readl(dsim->regs + DSIM_LP_SCATTER);
	dsim->saved_s3d_ctrl = readl(dsim->regs + DSIM_S3D_CTRL);
	dsim->saved_cprs_ctrl = readl(dsim->regs + DSIM_CPRS_CTRL);
	dsim->saved_slice01 = readl(dsim->regs + DSIM_SLICE01);
	dsim->saved_slice23 = readl(dsim->regs + DSIM_SLICE23);
	dsim->saved_cmd_config = readl(dsim->regs + DSIM_CMD_CONFIG);
	dsim->saved_cmd_te_ctrl0 = readl(dsim->regs + DSIM_CMD_TE_CTRL0);
	dsim->saved_cmd_te_ctrl1 = readl(dsim->regs + DSIM_CMD_TE_CTRL1);
	dsim->saved_video_timer = readl(dsim->regs + DSIM_VIDEO_TIMER);
	dsim->saved_bist_ctrl0 = readl(dsim->regs + DSIM_BIST_CTRL0);
	dsim->saved_bist_ctrl1 = readl(dsim->regs + DSIM_BIST_CTRL1);
	dsim->saved_csis_lb = readl(dsim->regs + DSIM_CSIS_LB);
	dsim->saved_pllctrl = readl(dsim->regs + DSIM_PLLCTRL);
	dsim->saved_pll_ctrl1 = readl(dsim->regs + DSIM_PLL_CTRL1);
	dsim->saved_pll_ctrl2 = readl(dsim->regs + DSIM_PLL_CTRL2);
	dsim->saved_plltmr = readl(dsim->regs + DSIM_PLLTMR);
	for (i = 0; i < 4; i++) {
		dsim->saved_phyctrl_b[i] = readl(dsim->regs + DSIM_PHYCTRL_B1 + i * 4);
		dsim->saved_phyctrl_m[i] = readl(dsim->regs + DSIM_PHYCTRL_M1 + i * 4);
	}
	for (i = 0; i < 3; i++)
		dsim->saved_phy_timing[i] = readl(dsim->regs + DSIM_PHY_TIMING + i * 4);

	dsim->state_saved = !!(dsim->saved_pllctrl & DSIM_PLLCTRL_PLL_EN);
	dev_info(dsim->dev,
		 "saved boot DSIM: swrst=0x%x clk=0x%x cfg=0x%x pll=0x%x phy_con=0x%x resol=0x%x esc=0x%x cmd=0x%x tout=0x%x\n",
		 dsim->saved_swrst, dsim->saved_clk_ctrl, dsim->saved_config,
		 dsim->saved_pllctrl, dsim->saved_phy_con, dsim->saved_resol,
		 dsim->saved_escmode, dsim->saved_cmd_config, dsim->saved_timeout);

	if (dsim->aclk)
		clk_disable_unprepare(dsim->aclk);
}

static void exynos9610_dsim_sw_reset(struct exynos9610_dsim *dsim)
{
	u32 val;
	int ret;

	val = readl(dsim->regs + DSIM_SWRST);
	writel(val | DSIM_SWRST_RESET, dsim->regs + DSIM_SWRST);
	ret = readl_poll_timeout_atomic(dsim->regs + DSIM_SWRST, val,
					!(val & DSIM_SWRST_RESET), 10, 10000);
	if (ret)
		dev_err(dsim->dev, "DSIM SW reset timeout (0x%x)\n", val);
}

static void exynos9610_dsim_reinit(struct exynos9610_dsim *dsim)
{
	u32 val, clk_pre;
	int i, ret;

	if (!dsim->state_saved)
		return;

	clk_pre = readl(dsim->regs + DSIM_CLK_CTRL) & ~DSIM_CLK_CTRL_CLOCK_SEL;
	writel(clk_pre, dsim->regs + DSIM_CLK_CTRL);

	if (dsim->disp_ss) {
		regmap_update_bits(dsim->disp_ss, DISP_DPU_MIPI_PHY_CON,
				   SEL_RESET_DPHY_MASK | M_RESETN_M4S4_TOP_MASK,
				   0);
	}

	exynos9610_dsim_sw_reset(dsim);

	clk_pre = dsim->saved_clk_ctrl &
		  (DSIM_CLK_CTRL_ESCCLK_EN | 0xff);
	writel(clk_pre, dsim->regs + DSIM_CLK_CTRL);

	for (i = 0; i < 3; i++)
		writel(dsim->saved_phy_timing[i],
		       dsim->regs + DSIM_PHY_TIMING + i * 4);
	writel(dsim->saved_pll_ctrl1, dsim->regs + DSIM_PLL_CTRL1);
	writel(dsim->saved_pll_ctrl2, dsim->regs + DSIM_PLL_CTRL2);
	for (i = 0; i < 4; i++) {
		writel(dsim->saved_phyctrl_b[i],
		       dsim->regs + DSIM_PHYCTRL_B1 + i * 4);
		writel(dsim->saved_phyctrl_m[i],
		       dsim->regs + DSIM_PHYCTRL_M1 + i * 4);
	}
	writel(dsim->saved_plltmr, dsim->regs + DSIM_PLLTMR);

	writel(dsim->saved_pllctrl & ~DSIM_PLLCTRL_PLL_EN,
	       dsim->regs + DSIM_PLLCTRL);
	writel(DSIM_INTSRC_PLL_STABLE, dsim->regs + DSIM_INTSRC);
	writel(dsim->saved_pllctrl | DSIM_PLLCTRL_PLL_EN,
	       dsim->regs + DSIM_PLLCTRL);

	ret = readl_poll_timeout_atomic(dsim->regs + DSIM_LINK_STATUS3, val,
					val & DSIM_LINK_STATUS3_PLL_STABLE,
					10, 10000);
	if (ret)
		dev_err(dsim->dev, "DSIM PLL lock timeout (status3=0x%x)\n", val);

	writel(dsim->saved_config, dsim->regs + DSIM_CONFIG);
	udelay(400);

	writel(dsim->saved_swrst & ~(DSIM_SWRST_RESET | DSIM_SWRST_FUNCRST),
	       dsim->regs + DSIM_SWRST);

	if (dsim->disp_ss) {
		regmap_update_bits(dsim->disp_ss, DISP_DPU_MIPI_PHY_CON,
				   SEL_RESET_DPHY_MASK | M_RESETN_M4S4_TOP_MASK,
				   M_RESETN_M4S4_TOP_MASK);
	}
	udelay(400);

	writel(dsim->saved_clk_ctrl &
	       ~(DSIM_CLK_CTRL_TX_REQUEST_HSCLK | DSIM_CLK_CTRL_CLKLANE_ONOFF),
	       dsim->regs + DSIM_CLK_CTRL);

	writel(dsim->saved_deskew_ctrl, dsim->regs + DSIM_DESKEW_CTRL);
	writel(dsim->saved_timeout, dsim->regs + DSIM_TIMEOUT);
	writel(dsim->saved_escmode, dsim->regs + DSIM_ESCMODE);
	writel(dsim->saved_num_of_transfer, dsim->regs + DSIM_NUM_OF_TRANSFER);
	writel(dsim->saved_underrun_ctrl, dsim->regs + DSIM_UNDERRUN_CTRL);
	writel(dsim->saved_threshold, dsim->regs + DSIM_THRESHOLD);
	writel(dsim->saved_resol, dsim->regs + DSIM_RESOL);
	writel(dsim->saved_vporch, dsim->regs + DSIM_VPORCH);
	writel(dsim->saved_hporch, dsim->regs + DSIM_HPORCH);
	writel(dsim->saved_sync, dsim->regs + DSIM_SYNC);
	writel(dsim->saved_sfr_ctrl, dsim->regs + DSIM_SFR_CTRL);
	writel(dsim->saved_lp_scatter, dsim->regs + DSIM_LP_SCATTER);
	writel(dsim->saved_s3d_ctrl, dsim->regs + DSIM_S3D_CTRL);
	writel(dsim->saved_cprs_ctrl, dsim->regs + DSIM_CPRS_CTRL);
	writel(dsim->saved_slice01, dsim->regs + DSIM_SLICE01);
	writel(dsim->saved_slice23, dsim->regs + DSIM_SLICE23);
	writel(dsim->saved_cmd_config, dsim->regs + DSIM_CMD_CONFIG);
	writel(dsim->saved_cmd_te_ctrl0, dsim->regs + DSIM_CMD_TE_CTRL0);
	writel(dsim->saved_cmd_te_ctrl1, dsim->regs + DSIM_CMD_TE_CTRL1);
	writel(dsim->saved_video_timer, dsim->regs + DSIM_VIDEO_TIMER);
	writel(dsim->saved_bist_ctrl0, dsim->regs + DSIM_BIST_CTRL0);
	writel(dsim->saved_bist_ctrl1, dsim->regs + DSIM_BIST_CTRL1);
	writel(dsim->saved_csis_lb, dsim->regs + DSIM_CSIS_LB);

	dev_info(dsim->dev,
		 "reinitialized DSIM (status3=0x%x dphy=0x%x link0=0x%x link1=0x%x mipi=0x%x)\n",
		 readl(dsim->regs + DSIM_LINK_STATUS3),
		 readl(dsim->regs + DSIM_DPHY_STATUS),
		 readl(dsim->regs + DSIM_LINK_STATUS0),
		 readl(dsim->regs + DSIM_LINK_STATUS1),
		 readl(dsim->regs + DSIM_MIPI_STATUS));
}

static void exynos9610_dsim_bridge_pre_enable(struct drm_bridge *bridge,
					      struct drm_bridge_state *old_state)
{
	struct exynos9610_dsim *dsim = bridge_to_dsim(bridge);
	u32 clk_ctrl;

	if (dsim->enabled)
		return;

	pm_runtime_get_sync(dsim->dev);
	if (dsim->aclk)
		clk_prepare_enable(dsim->aclk);
	if (dsim->phy && !dsim->phy_powered) {
		phy_power_on(dsim->phy);
		dsim->phy_powered = true;
	}
	if (dsim->pmu)
		regmap_update_bits(dsim->pmu, DSIM_PMU_PHY_ISOL_OFFSET,
				   BIT(0), BIT(0));

	if (!(readl(dsim->regs + DSIM_LINK_STATUS3) &
	      DSIM_LINK_STATUS3_PLL_STABLE)) {
		exynos9610_dsim_reinit(dsim);
	} else {
		u32 dphy_val;
		int ret;

		if (dsim->disp_ss)
			regmap_update_bits(dsim->disp_ss, DISP_DPU_MIPI_PHY_CON,
					   SEL_RESET_DPHY_MASK, 0);
		clk_ctrl = readl(dsim->regs + DSIM_CLK_CTRL);
		clk_ctrl |= DSIM_CLK_CTRL_ESCCLK_EN | DSIM_CLK_CTRL_WORDCLK_EN |
			    DSIM_CLK_CTRL_TX_REQUEST_HSCLK |
			    (dsim->saved_clk_ctrl & DSIM_CLK_CTRL_CLKLANE_ONOFF);
		writel(clk_ctrl, dsim->regs + DSIM_CLK_CTRL);

		ret = readl_poll_timeout_atomic(dsim->regs + DSIM_DPHY_STATUS,
						dphy_val,
						dphy_val & DSIM_DPHY_STATUS_TX_READY_HS_CLK,
						10, 10000);
		if (ret)
			dev_err(dsim->dev,
				"DSIM handoff HS clk ready timeout (dphy=0x%x)\n",
				dphy_val);
	}

	writel(0xffffffff, dsim->regs + DSIM_INTSRC);
	exynos9610_dsim_set_int(dsim, true);

	dsim->enabled = true;
	if (dsim->irq > 0)
		enable_irq(dsim->irq);
}

static void exynos9610_dsim_bridge_enable(struct drm_bridge *bridge,
					  struct drm_bridge_state *old_state)
{
	struct exynos9610_dsim *dsim = bridge_to_dsim(bridge);

	exynos9610_dsim_bridge_pre_enable(bridge, old_state);
	exynos9610_dsim_enable_hs_clk(dsim);
}

static void exynos9610_dsim_bridge_disable(struct drm_bridge *bridge,
					   struct drm_bridge_state *old_state)
{
	struct exynos9610_dsim *dsim = bridge_to_dsim(bridge);
	u32 clk_ctrl, pll_ctrl;

	if (!dsim->enabled)
		return;

	if (dsim->irq > 0)
		disable_irq(dsim->irq);
	exynos9610_dsim_set_int(dsim, false);
	writel(0xffffffff, dsim->regs + DSIM_INTSRC);

	clk_ctrl = readl(dsim->regs + DSIM_CLK_CTRL);
	clk_ctrl &= ~(DSIM_CLK_CTRL_TX_REQUEST_HSCLK |
		      DSIM_CLK_CTRL_ESCCLK_EN | DSIM_CLK_CTRL_WORDCLK_EN);
	writel(clk_ctrl, dsim->regs + DSIM_CLK_CTRL);

	pll_ctrl = readl(dsim->regs + DSIM_PLLCTRL);
	writel(pll_ctrl & ~DSIM_PLLCTRL_PLL_EN, dsim->regs + DSIM_PLLCTRL);

	exynos9610_dsim_sw_reset(dsim);

	if (dsim->phy && dsim->phy_powered) {
		phy_power_off(dsim->phy);
		dsim->phy_powered = false;
	}

	if (dsim->aclk)
		clk_disable_unprepare(dsim->aclk);
	pm_runtime_put_sync(dsim->dev);

	dsim->enabled = false;
}

static const struct drm_bridge_funcs exynos9610_dsim_bridge_funcs = {
	.attach = exynos9610_dsim_bridge_attach,
	.atomic_pre_enable = exynos9610_dsim_bridge_pre_enable,
	.atomic_enable = exynos9610_dsim_bridge_enable,
	.atomic_post_disable = exynos9610_dsim_bridge_disable,
	.atomic_duplicate_state = drm_atomic_helper_bridge_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_bridge_destroy_state,
	.atomic_reset = drm_atomic_helper_bridge_reset,
};

static int exynos9610_dsim_bind(struct device *dev, struct device *master,
				void *data)
{
	struct exynos9610_dsim *dsim = dev_get_drvdata(dev);
	struct drm_device *drm_dev = data;
	int ret;

	drm_simple_encoder_init(drm_dev, &dsim->encoder, DRM_MODE_ENCODER_TMDS);

	ret = exynos_drm_set_possible_crtcs(&dsim->encoder,
					    EXYNOS_DISPLAY_TYPE_LCD);
	if (ret < 0)
		return ret;

	return mipi_dsi_host_register(&dsim->dsi_host);
}

static void exynos9610_dsim_unbind(struct device *dev, struct device *master,
				   void *data)
{
	struct exynos9610_dsim *dsim = dev_get_drvdata(dev);

	mipi_dsi_host_unregister(&dsim->dsi_host);
}

static const struct component_ops exynos9610_dsim_component_ops = {
	.bind = exynos9610_dsim_bind,
	.unbind = exynos9610_dsim_unbind,
};

static int exynos9610_dsim_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct exynos9610_dsim *dsim;

	dsim = devm_kzalloc(dev, sizeof(*dsim), GFP_KERNEL);
	if (!dsim)
		return -ENOMEM;

	dsim->bridge.funcs = &exynos9610_dsim_bridge_funcs;
	dsim->bridge.of_node = dev->of_node;

	dsim->dev = dev;
	dsim->dsi_host.dev = dev;
	dsim->dsi_host.ops = &exynos9610_dsim_host_ops;
	mutex_init(&dsim->cmd_lock);
	init_completion(&dsim->ph_wr_comp);
	init_completion(&dsim->rd_comp);

	dsim->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(dsim->regs))
		return PTR_ERR(dsim->regs);

	dsim->aclk = devm_clk_get_optional(dev, "aclk");
	if (IS_ERR(dsim->aclk))
		return PTR_ERR(dsim->aclk);

	dsim->pmu = syscon_regmap_lookup_by_phandle(dev->of_node,
						    "samsung,pmu-syscon");
	if (IS_ERR(dsim->pmu))
		dsim->pmu = NULL;

	dsim->disp_ss = syscon_regmap_lookup_by_phandle(dev->of_node,
							"samsung,disp-sysreg");
	if (IS_ERR(dsim->disp_ss))
		dsim->disp_ss = NULL;

	dsim->phy = devm_phy_get(dev, "dsim_dphy");
	if (IS_ERR(dsim->phy))
		return dev_err_probe(dev, PTR_ERR(dsim->phy),
				     "failed to get dsim_dphy\n");
	{
		int ret;

		ret = phy_init(dsim->phy);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to init dsim_dphy\n");
		ret = phy_power_on(dsim->phy);
		if (ret) {
			phy_exit(dsim->phy);
			return dev_err_probe(dev, ret,
					     "failed to power on dsim_dphy\n");
		}
	}
	dsim->phy_powered = true;
	exynos9610_dsim_save_boot_state(dsim);

	dsim->irq = platform_get_irq_optional(pdev, 0);
	if (dsim->irq > 0) {
		int ret;

		irq_set_status_flags(dsim->irq, IRQ_NOAUTOEN);
		ret = devm_request_irq(dev, dsim->irq,
				       exynos9610_dsim_irq_handler,
				       0, dev_name(dev), dsim);
		if (ret) {
			phy_power_off(dsim->phy);
			phy_exit(dsim->phy);
			dev_err(dev, "failed to request dsim irq: %d\n", ret);
			return ret;
		}
	}

	dsim->bridge.of_node = dev->of_node;
	drm_bridge_add(&dsim->bridge);

	platform_set_drvdata(pdev, dsim);
	devm_pm_runtime_enable(dev);

	return component_add(dev, &exynos9610_dsim_component_ops);
}

static void exynos9610_dsim_remove(struct platform_device *pdev)
{
	struct exynos9610_dsim *dsim = platform_get_drvdata(pdev);

	component_del(&pdev->dev, &exynos9610_dsim_component_ops);
	drm_bridge_remove(&dsim->bridge);
	if (dsim->phy) {
		if (dsim->phy_powered) {
			phy_power_off(dsim->phy);
			dsim->phy_powered = false;
		}
		phy_exit(dsim->phy);
	}
}

static const struct of_device_id exynos9610_dsim_of_match[] = {
	{ .compatible = "samsung,exynos9610-dsim" },
	{  }
};
MODULE_DEVICE_TABLE(of, exynos9610_dsim_of_match);

struct platform_driver exynos9610_dsim_driver = {
	.probe = exynos9610_dsim_probe,
	.remove = exynos9610_dsim_remove,
	.driver = {
		.name = "exynos9610-dsim",
		.of_match_table = exynos9610_dsim_of_match,
	},
};
