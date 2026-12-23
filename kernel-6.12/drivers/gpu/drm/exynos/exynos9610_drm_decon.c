// SPDX-License-Identifier: GPL-2.0-only

#include <linux/clk.h>
#include <linux/component.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <soc/samsung/bts.h>
#include <soc/samsung/exynos_pm_qos.h>

#include <drm/drm_atomic.h>
#include <drm/drm_blend.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_vblank.h>

#include "exynos9610_dpp_coef.h"

#include "exynos_drm_crtc.h"
#include "exynos_drm_drv.h"
#include "exynos_drm_fb.h"
#include "exynos_drm_plane.h"

#define DECON_GLOBAL_CONTROL			0x0000
#define DECON_GLOBAL_CONTROL_SRESET		BIT(28)
#define DECON_GLOBAL_CONTROL_OP_MODE_CMD	BIT(8)
#define DECON_GLOBAL_CONTROL_IDLE_STATUS	BIT(5)
#define DECON_GLOBAL_CONTROL_RUN_STATUS		BIT(4)
#define DECON_GLOBAL_CONTROL_DECON_EN		BIT(1)
#define DECON_GLOBAL_CONTROL_DECON_EN_F		BIT(0)

#define DECON_SRAM_SHARE_ENABLE			0x0030
#define DECON_SRAM0_1_SHARE_EN			(BIT(12) | BIT(16))

#define DECON_INTERRUPT_ENABLE			0x0040
#define DECON_INT_FRAME_DONE_EN			BIT(13)
#define DECON_INT_FRAME_START_EN		BIT(12)
#define DECON_INT_EN				BIT(0)

#define DECON_INTERRUPT_PENDING			0x004c
#define DECON_INT_FRAME_DONE_PEND		BIT(13)
#define DECON_INT_FRAME_START_PEND		BIT(12)
#define DECON_INTERRUPT_PENDING_EXT		0x0050

#define DECON_SHADOW_REG_UPDATE_REQ		0x0060
#define DECON_SHADOW_REG_UPDATE_GLOBAL		BIT(31)
#define DECON_SHADOW_REG_UPDATE_ALL_WIN		0x3f

#define DECON_HW_SW_TRIG_CONTROL		0x0070
#define DECON_SW_TRIG_EN			BIT(8)
#define DECON_HW_TRIG_MASK			BIT(4)
#define DECON_HW_TRIG_EN			BIT(0)

#define DECON_CLOCK_CONTROL_0			0x00f0
#define DECON_CLOCK_CONTROL_0_CG_MASK		0x11111
#define DECON_CLOCK_CONTROL_0_QACTIVE_MASK	(BIT(24) | BIT(28))

#define DECON_SCALED_SIZE_CONTROL_0		0x00a0
#define DECON_OUTFIFO_SIZE_CONTROL_0		0x0120
#define DECON_BLENDER_BG_IMAGE_SIZE_0		0x0200
#define DECON_BLENDER_BG_IMAGE_COLOR_0		0x0208
#define DECON_BLENDER_BG_IMAGE_COLOR_1		0x020c
#define DECON_SIZE_HW(w, h)			((((h) & 0x3fff) << 16) | ((w) & 0x3fff))

#define DECON_DATA_PATH_CONTROL_0		0x0214
#define DECON_WIN_MAPCOLOR_EN_F(w)		BIT(4 * (w) + 1)
#define DECON_WIN_EN_F(w)			BIT(4 * (w))
#define DECON_DATA_PATH_CONTROL_1		0x0218
#define DECON_WIN_CHMAP_F(w, ch)		(((ch) & 0x7) << (4 * (w)))
#define DECON_WIN_CHMAP_MASK(w)			(0x7U << (4 * (w)))

#define DECON_WIN_CONTROL_0(w)			(0x1000 + ((w) * 0x30))
#define DECON_WIN_ALPHA0_F(v)			(((v) & 0xff) << 16)
#define DECON_WIN_FUNC_F(v)			(((v) & 0xf) << 8)
#define DECON_WIN_ALPHA_MULT_AF			2
#define DECON_PD_FUNC_COPY			0x1
#define DECON_PD_FUNC_USER_DEFINED		0xd
#define DECON_WIN_CONTROL_1(w)			(0x1004 + ((w) * 0x30))
#define DECON_WIN_BND_COEF(fgd, bgd, fga, bga)	\
	((((fgd) & 0xf) << 24) | (((bgd) & 0xf) << 16) | \
	 (((fga) & 0xf) << 8) | ((bga) & 0xf))
#define DECON_BND_ONE				0x1
#define DECON_BND_AF				0x2
#define DECON_BND_1_M_AF			0x3
#define DECON_BND_PLANE_ALPHA0			0x6
#define DECON_BND_ALPHA_MULT			0xa
#define DECON_BND_1_M_ALPHA_MULT		0xb
#define DECON_WIN_START_POSITION(w)		(0x1008 + ((w) * 0x30))
#define DECON_WIN_COLORMAP_0(w)			(0x1010 + ((w) * 0x30))
#define DECON_WIN_COLORMAP_1(w)			(0x1014 + ((w) * 0x30))
#define DECON_WIN_END_POSITION(w)		(0x100c + ((w) * 0x30))
#define DECON_WIN_POS(x, y)			((((y) & 0x3fff) << 16) | ((x) & 0x3fff))

#define DPU_DMA_QCH_EN				0x000c
#define DPU_DMA_GLB_CGEN			0x0014
#define DPU_DMA_QOS_LUT07_00			0x0070
#define DPU_DMA_QOS_LUT15_08			0x0074
#define DPU_DMA_RECOVERY_NUM_CTRL		0x0080

#define IDMA_ENABLE				0x0000
#define IDMA_SRAM_CLOCK_GATE_EN			BIT(9)
#define IDMA_SFR_UPDATE_FORCE			BIT(4)
#define IDMA_SRSET				BIT(24)
#define IDMA_DYNAMIC_GATING_EN			0x0058
#define IDMA_IRQ				0x0004
#define IDMA_IN_CON				0x0008
#define IDMA_ROTATION_MASK			(0x7 << 8)
#define IDMA_AFBC_EN				BIT(7)
#define IDMA_IN_CHROMINANCE_STRIDE_SEL		BIT(4)
#define IDMA_BLOCK_EN				BIT(3)
#define IDMA_OUT_CON				0x000c
#define IDMA_OUT_FRAME_ALPHA(v)			(((v) & 0xff) << 24)
#define IDMA_IMG_FORMAT_SHIFT			11
#define IDMA_IMG_FORMAT_MASK			(0x3f << 11)
#define IDMA_IMG_FORMAT_ARGB8888		0
#define IDMA_IMG_FORMAT_ABGR8888		1
#define IDMA_IMG_FORMAT_RGBA8888		2
#define IDMA_IMG_FORMAT_BGRA8888		3
#define IDMA_IMG_FORMAT_XRGB8888		4
#define IDMA_IMG_FORMAT_XBGR8888		5
#define IDMA_IMG_FORMAT_RGBX8888		6
#define IDMA_IMG_FORMAT_BGRX8888		7
#define IDMA_IMG_FORMAT_RGB565			8
#define IDMA_IMG_FORMAT_YUV420_2P		24
#define IDMA_IMG_FORMAT_YVU420_2P		25
#define IDMA_SRC_SIZE				0x0010
#define IDMA_SRC_OFFSET				0x0014
#define IDMA_IMG_SIZE				0x0018
#define IDMA_CHROMINANCE_STRIDE			0x0020
#define IDMA_IN_BASE_ADDR_Y			0x0040
#define IDMA_IN_BASE_ADDR_C			0x0044
#define IDMA_RECOVERY_CTRL			0x005c
#define IDMA_RECOVERY_EN			BIT(0)

#define DPP_ENABLE				0x0000
#define DPP_ALL_CLOCK_GATE_EN_MASK		(0x7 << 8)
#define DPP_SFR_UPDATE_FORCE			BIT(4)
#define DPP_DYNAMIC_GATING_EN			0x0a54
#define DPP_LINECNT_CON				0x0d00
#define DPP_IN_CON				0x0008
#define DPP_CSC_TYPE(v)				(((v) & 0x3) << 18)
#define DPP_CSC_RANGE(v)			(((v) & 0x1) << 17)
#define DPP_CSC_MODE(v)				(((v) & 0x1) << 16)
#define DPP_ALPHA_SEL				BIT(3)
#define DPP_IMG_FORMAT_ARGB8888			(0 << 0)
#define DPP_IMG_FORMAT_YUV420_8P		(2 << 0)
#define DPP_IMG_SIZE				0x0018
#define DPP_SCALED_IMG_SIZE			0x002c
#define DPP_MAIN_H_RATIO			0x0044
#define DPP_MAIN_V_RATIO			0x0048
#define DPP_H_COEF(n, s, x)			(0x290 + (n) * 0x4 + (s) * 0x24 + (x) * 0x200)
#define DPP_V_COEF(n, s, x)			(0x200 + (n) * 0x4 + (s) * 0x24 + (x) * 0x200)

#define DPP_SC_RATIO_MAX			((1 << 20) * 8 / 8)
#define DPP_SC_RATIO_7_8			((1 << 20) * 8 / 7)
#define DPP_SC_RATIO_6_8			((1 << 20) * 8 / 6)
#define DPP_SC_RATIO_5_8			((1 << 20) * 8 / 5)
#define DPP_SC_RATIO_4_8			((1 << 20) * 8 / 4)
#define DPP_SC_RATIO_3_8			((1 << 20) * 8 / 3)

#define DECON9610_MAX_WINDOWS			4

struct exynos9610_dpp_win {
	void __iomem *dma_regs;
	void __iomem *dpp_regs;
	u32 ch_id;
};

struct exynos9610_decon {
	struct device *dev;
	struct drm_device *drm_dev;
	struct exynos_drm_crtc *crtc;
	struct exynos_drm_plane planes[DECON9610_MAX_WINDOWS];
	struct exynos_drm_plane_config plane_configs[DECON9610_MAX_WINDOWS];
	struct exynos9610_dpp_win wins[DECON9610_MAX_WINDOWS];
	unsigned int num_wins;
	int win_ch[DECON9610_MAX_WINDOWS];
	int plane_hw_win[DECON9610_MAX_WINDOWS];
	void __iomem *regs;
	void __iomem *dma_common;
	struct regmap *disp_ss;
	struct clk *aclk;
	spinlock_t reg_lock;
	int done_irq;
	int te_irq;
	bool irqs_enabled;
	bool te_irq_enabled;
	bool suspended;
	bool hw_running;
	bool i80_mode;
	bool vblank_enabled;
	struct bts_bw last_bw;
	struct exynos_pm_qos_request disp_qos;
	int last_h_sc;
	int last_v_sc;
};

static const u32 decon9610_vg_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_XBGR8888,
	DRM_FORMAT_ABGR8888,
	DRM_FORMAT_RGBX8888,
	DRM_FORMAT_RGBA8888,
	DRM_FORMAT_BGRX8888,
	DRM_FORMAT_BGRA8888,
	DRM_FORMAT_RGB565,
	DRM_FORMAT_NV12,
	DRM_FORMAT_NV21,
};

static const u64 decon9610_gf_modifiers[] = {
	DRM_FORMAT_MOD_ARM_CODE(DRM_FORMAT_MOD_ARM_TYPE_MISC, 1ULL),
	DRM_FORMAT_MOD_ARM_AFBC(AFBC_FORMAT_MOD_BLOCK_SIZE_16x16),
	DRM_FORMAT_MOD_ARM_AFBC(AFBC_FORMAT_MOD_BLOCK_SIZE_16x16 |
				AFBC_FORMAT_MOD_YTR),
	DRM_FORMAT_MOD_ARM_AFBC(AFBC_FORMAT_MOD_BLOCK_SIZE_16x16 |
				AFBC_FORMAT_MOD_SPARSE),
	DRM_FORMAT_MOD_ARM_AFBC(AFBC_FORMAT_MOD_BLOCK_SIZE_16x16 |
				AFBC_FORMAT_MOD_SPARSE |
				AFBC_FORMAT_MOD_YTR),
	DRM_FORMAT_MOD_LINEAR,
	DRM_FORMAT_MOD_SAMSUNG_COLORMAP,
	DRM_FORMAT_MOD_INVALID,
};

static const enum drm_plane_type decon9610_win_types[DECON9610_MAX_WINDOWS] = {
	DRM_PLANE_TYPE_PRIMARY,
	DRM_PLANE_TYPE_OVERLAY,
	DRM_PLANE_TYPE_OVERLAY,
	DRM_PLANE_TYPE_CURSOR,
};

static const u32 decon9610_win_ch_map[DECON9610_MAX_WINDOWS] = {
	0,
	1,
	2,
	3,
};

static u32 decon9610_idma_format(u32 fourcc)
{
	switch (fourcc) {
	case DRM_FORMAT_ARGB8888:
		return IDMA_IMG_FORMAT_ARGB8888;
	case DRM_FORMAT_ABGR8888:
		return IDMA_IMG_FORMAT_ABGR8888;
	case DRM_FORMAT_RGBA8888:
		return IDMA_IMG_FORMAT_ABGR8888;
	case DRM_FORMAT_BGRA8888:
		return IDMA_IMG_FORMAT_BGRA8888;
	case DRM_FORMAT_XRGB8888:
		return IDMA_IMG_FORMAT_XRGB8888;
	case DRM_FORMAT_XBGR8888:
		return IDMA_IMG_FORMAT_XBGR8888;
	case DRM_FORMAT_RGBX8888:
		return IDMA_IMG_FORMAT_RGBX8888;
	case DRM_FORMAT_BGRX8888:
		return IDMA_IMG_FORMAT_BGRX8888;
	case DRM_FORMAT_RGB565:
		return IDMA_IMG_FORMAT_RGB565;
	case DRM_FORMAT_NV12:
		return IDMA_IMG_FORMAT_YVU420_2P;
	case DRM_FORMAT_NV21:
		return IDMA_IMG_FORMAT_YUV420_2P;
	default:
		return IDMA_IMG_FORMAT_XRGB8888;
	}
}

static void decon9610_update_bits(struct exynos9610_decon *ctx, u32 reg,
				  u32 mask, u32 val)
{
	u32 tmp = readl(ctx->regs + reg);

	tmp &= ~mask;
	tmp |= val & mask;
	writel(tmp, ctx->regs + reg);
}

static void decon9610_atomic_enable(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	const struct drm_display_mode *mode = &crtc->base.state->adjusted_mode;
	u32 size;

	if (!ctx->suspended)
		return;

	pm_runtime_get_sync(ctx->dev);
	if (ctx->aclk)
		clk_prepare_enable(ctx->aclk);

	ctx->i80_mode = crtc->i80_mode;
	ctx->last_h_sc = -1;
	ctx->last_v_sc = -1;

	writel(DECON_SRAM0_1_SHARE_EN, ctx->regs + DECON_SRAM_SHARE_ENABLE);

	if (!(readl(ctx->regs + DECON_GLOBAL_CONTROL) &
	      DECON_GLOBAL_CONTROL_RUN_STATUS)) {
		size = DECON_SIZE_HW(mode->hdisplay, mode->vdisplay);
		decon9610_update_bits(ctx, DECON_GLOBAL_CONTROL,
				      DECON_GLOBAL_CONTROL_OP_MODE_CMD,
				      ctx->i80_mode ?
				      DECON_GLOBAL_CONTROL_OP_MODE_CMD : 0);
		writel(size, ctx->regs + DECON_BLENDER_BG_IMAGE_SIZE_0);
		writel(0, ctx->regs + DECON_BLENDER_BG_IMAGE_COLOR_0);
		writel(0, ctx->regs + DECON_BLENDER_BG_IMAGE_COLOR_1);
		writel(size, ctx->regs + DECON_SCALED_SIZE_CONTROL_0);
		writel(size, ctx->regs + DECON_OUTFIFO_SIZE_CONTROL_0);
		decon9610_update_bits(ctx, DECON_GLOBAL_CONTROL,
				      DECON_GLOBAL_CONTROL_DECON_EN |
				      DECON_GLOBAL_CONTROL_DECON_EN_F,
				      DECON_GLOBAL_CONTROL_DECON_EN |
				      DECON_GLOBAL_CONTROL_DECON_EN_F);
		writel(DECON_SHADOW_REG_UPDATE_GLOBAL,
		       ctx->regs + DECON_SHADOW_REG_UPDATE_REQ);
	} else if (ctx->i80_mode) {
		decon9610_update_bits(ctx, DECON_HW_SW_TRIG_CONTROL,
				      DECON_HW_TRIG_EN | DECON_HW_TRIG_MASK,
				      DECON_HW_TRIG_MASK);
	}

	decon9610_update_bits(ctx, DECON_CLOCK_CONTROL_0,
			      DECON_CLOCK_CONTROL_0_CG_MASK |
			      DECON_CLOCK_CONTROL_0_QACTIVE_MASK, 0);
	if (ctx->disp_ss)
		regmap_update_bits(ctx->disp_ss, 0x0010, BIT(0), BIT(0));

	if (ctx->dma_common) {
		writel(1, ctx->dma_common + DPU_DMA_QCH_EN);
		writel(0, ctx->dma_common + DPU_DMA_GLB_CGEN);
		writel(0x44444444, ctx->dma_common + DPU_DMA_QOS_LUT07_00);
		writel(0x44444444, ctx->dma_common + DPU_DMA_QOS_LUT15_08);
	}
	for (size = 0; size < ctx->num_wins; size++) {
		if (ctx->wins[size].dma_regs) {
			u32 en = readl(ctx->wins[size].dma_regs + IDMA_ENABLE);

			en &= ~IDMA_SRAM_CLOCK_GATE_EN;
			writel(en, ctx->wins[size].dma_regs + IDMA_ENABLE);
			writel(0, ctx->wins[size].dma_regs + IDMA_DYNAMIC_GATING_EN);
			writel(IDMA_OUT_FRAME_ALPHA(0xff),
			       ctx->wins[size].dma_regs + IDMA_OUT_CON);
		}
		if (ctx->wins[size].dpp_regs) {
			u32 en = readl(ctx->wins[size].dpp_regs + DPP_ENABLE);

			en &= ~DPP_ALL_CLOCK_GATE_EN_MASK;
			writel(en, ctx->wins[size].dpp_regs + DPP_ENABLE);
			writel(0, ctx->wins[size].dpp_regs + DPP_DYNAMIC_GATING_EN);
			writel(1, ctx->wins[size].dpp_regs + DPP_LINECNT_CON);
		}
	}

	ctx->hw_running = true;
	ctx->suspended = false;
	if (!ctx->irqs_enabled) {
		writel(0xffffffff, ctx->regs + DECON_INTERRUPT_PENDING);
		writel(0xffffffff, ctx->regs + DECON_INTERRUPT_PENDING_EXT);
		if (ctx->done_irq > 0)
			enable_irq(ctx->done_irq);
		ctx->irqs_enabled = true;
	}
	exynos_pm_qos_update_request(&ctx->disp_qos, 400000);
}

static void decon9610_atomic_disable(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	int i;

	if (ctx->suspended)
		return;

	for (i = 0; i < ctx->num_wins; i++) {
		decon9610_update_bits(ctx, DECON_DATA_PATH_CONTROL_0,
				      DECON_WIN_EN_F(i), 0);
		ctx->win_ch[i] = -1;
		ctx->plane_hw_win[i] = -1;
	}
	writel(DECON_SHADOW_REG_UPDATE_GLOBAL | DECON_SHADOW_REG_UPDATE_ALL_WIN,
	       ctx->regs + DECON_SHADOW_REG_UPDATE_REQ);

	decon9610_update_bits(ctx, DECON_GLOBAL_CONTROL,
			      DECON_GLOBAL_CONTROL_DECON_EN |
			      DECON_GLOBAL_CONTROL_DECON_EN_F, 0);
	usleep_range(17000, 20000);

	ctx->hw_running = false;
	ctx->suspended = true;
	if (ctx->irqs_enabled) {
		unsigned long flags;

		spin_lock_irqsave(&ctx->reg_lock, flags);
		if (ctx->te_irq_enabled && ctx->te_irq > 0) {
			disable_irq_nosync(ctx->te_irq);
			ctx->te_irq_enabled = false;
		}
		spin_unlock_irqrestore(&ctx->reg_lock, flags);
		if (ctx->done_irq > 0)
			disable_irq(ctx->done_irq);
		ctx->irqs_enabled = false;
	}

	if (ctx->aclk)
		clk_disable_unprepare(ctx->aclk);
	pm_runtime_put_sync(ctx->dev);

	bts_update_bw(BTS_BW_DECON0, (struct bts_bw){ 0 });
	ctx->last_bw = (struct bts_bw){ 0 };
	exynos_pm_qos_update_request(&ctx->disp_qos, 0);
}

static int decon9610_enable_vblank(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	unsigned long flags;

	if (ctx->suspended)
		return -EPERM;

	ctx->vblank_enabled = true;
	if (ctx->i80_mode) {
		spin_lock_irqsave(&ctx->reg_lock, flags);
		if (ctx->te_irq > 0 && !ctx->te_irq_enabled) {
			enable_irq(ctx->te_irq);
			ctx->te_irq_enabled = true;
		}
		spin_unlock_irqrestore(&ctx->reg_lock, flags);
	} else {
		decon9610_update_bits(ctx, DECON_INTERRUPT_ENABLE,
				      DECON_INT_EN | DECON_INT_FRAME_START_EN,
				      DECON_INT_EN | DECON_INT_FRAME_START_EN);
	}

	return 0;
}

static void decon9610_disable_vblank(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	unsigned long flags;

	ctx->vblank_enabled = false;
	if (ctx->i80_mode) {
		spin_lock_irqsave(&ctx->reg_lock, flags);
		if (ctx->te_irq_enabled && ctx->te_irq > 0) {
			disable_irq_nosync(ctx->te_irq);
			ctx->te_irq_enabled = false;
		}
		spin_unlock_irqrestore(&ctx->reg_lock, flags);
	}
	if (ctx->suspended)
		return;

	decon9610_update_bits(ctx, DECON_INTERRUPT_ENABLE,
			      DECON_INT_FRAME_DONE_EN | DECON_INT_FRAME_START_EN,
			      0);
}

static bool decon9610_needs_vg(const struct exynos_drm_plane_state *state)
{
	if (!state || !state->base.fb)
		return false;
	return state->base.fb->format->is_yuv ||
	       state->src.w != state->crtc.w ||
	       state->src.h != state->crtc.h;
}

static void decon9610_assign_channels(struct exynos9610_decon *ctx,
				      int ch_out[DECON9610_MAX_WINDOWS])
{
	unsigned int used = 0;
	unsigned int i, c;

	for (i = 0; i < ctx->num_wins; i++)
		ch_out[i] = -1;

	for (i = 0; i < ctx->num_wins; i++) {
		struct exynos_drm_plane_state *ps =
			to_exynos_plane_state(ctx->planes[i].base.state);

		if (!ps || !ps->base.crtc || !ps->base.fb)
			continue;
		if (!(used & BIT(0)) &&
		    ps->base.fb->modifier != DRM_FORMAT_MOD_LINEAR &&
		    ps->base.fb->modifier != DRM_FORMAT_MOD_SAMSUNG_COLORMAP) {
			ch_out[i] = 0;
			used |= BIT(0);
		} else if (!(used & BIT(1)) && decon9610_needs_vg(ps)) {
			ch_out[i] = 1;
			used |= BIT(1);
		}
	}

	for (i = 0; i < ctx->num_wins; i++) {
		struct exynos_drm_plane_state *ps =
			to_exynos_plane_state(ctx->planes[i].base.state);

		if (ch_out[i] >= 0 || !ps || !ps->base.crtc || !ps->base.fb)
			continue;
		if (ps->base.fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP)
			continue;
		if (!(used & BIT(i))) {
			ch_out[i] = i;
			used |= BIT(i);
		}
	}

	for (i = 0; i < ctx->num_wins; i++) {
		struct exynos_drm_plane_state *ps =
			to_exynos_plane_state(ctx->planes[i].base.state);

		if (ch_out[i] >= 0 || !ps || !ps->base.crtc || !ps->base.fb)
			continue;
		if (ps->base.fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP)
			continue;
		for (c = 0; c < ctx->num_wins; c++) {
			if (!(used & BIT(c))) {
				ch_out[i] = c;
				used |= BIT(c);
				break;
			}
		}
	}
}

static void decon9610_program_plane(struct exynos9610_decon *ctx,
				    unsigned int plane_idx,
				    unsigned int win, unsigned int ch)
{
	struct exynos_drm_plane_state *state =
		to_exynos_plane_state(ctx->planes[plane_idx].base.state);
	struct drm_framebuffer *fb = state->base.fb;
	struct exynos9610_dpp_win *hw;
	dma_addr_t dma_addr;
	u32 val, size;
	u8 alpha;
	u32 win_ctrl0, win_ctrl1 = 0;
	u32 pd_func = DECON_PD_FUNC_USER_DEFINED;

	bool is_colormap = (fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP);
	bool is_afbc = !is_colormap && fb->modifier != DRM_FORMAT_MOD_LINEAR;

	if (plane_idx >= ctx->num_wins || win >= ctx->num_wins || !fb)
		return;

	if (is_colormap) {
		u32 color = to_exynos_fb(fb)->colormap;
		u32 mc_a = (color >> 24) & 0xff;
		u32 mc_r = (color >> 16) & 0xff;
		u32 mc_g = (color >> 8) & 0xff;
		u32 mc_b = color & 0xff;

		writel((mc_a << 16) | mc_r, ctx->regs + DECON_WIN_COLORMAP_0(win));
		writel((mc_g << 16) | mc_b, ctx->regs + DECON_WIN_COLORMAP_1(win));
	} else {
		u32 src_x = state->src.x;
		u32 src_y = state->src.y;
		u32 src_w = state->src.w;
		u32 src_h = state->src.h;

		if (fb->format->is_yuv) {
			src_x &= ~1U;
			src_y &= ~1U;
			src_w &= ~1U;
			src_h &= ~1U;
		}

		hw = &ctx->wins[ch < ctx->num_wins ? ch : plane_idx];
		dma_addr = exynos_drm_fb_dma_addr(fb, 0);

		if (hw->dma_regs) {
			u32 bpp = fb->format->cpp[0] ?: 4;
			u32 src_w_stride = fb->pitches[0] / bpp;
			u32 idma_fmt = decon9610_idma_format(fb->format->format);

			val = readl(hw->dma_regs + IDMA_IN_CON);
			val &= ~(IDMA_IMG_FORMAT_MASK | IDMA_ROTATION_MASK |
				 IDMA_AFBC_EN | IDMA_IN_CHROMINANCE_STRIDE_SEL |
				 IDMA_BLOCK_EN);
			val |= idma_fmt << IDMA_IMG_FORMAT_SHIFT;
			if (is_afbc)
				val |= IDMA_AFBC_EN;
			if (fb->format->is_yuv && fb->format->num_planes > 1 &&
			    fb->pitches[1]) {
				val |= IDMA_IN_CHROMINANCE_STRIDE_SEL;
				writel(fb->pitches[1] & 0xffff,
				       hw->dma_regs + IDMA_CHROMINANCE_STRIDE);
			}
			writel(val, hw->dma_regs + IDMA_IN_CON);

			if (hw == &ctx->wins[0]) {
				u32 rcv = ctx->aclk ? clk_get_rate(ctx->aclk) / 1000 : 0;

				if (ctx->dma_common)
					writel(rcv ?: 400000,
					       ctx->dma_common + DPU_DMA_RECOVERY_NUM_CTRL);
				writel(is_afbc ? IDMA_RECOVERY_EN : 0,
				       hw->dma_regs + IDMA_RECOVERY_CTRL);
			}

			writel(IDMA_OUT_FRAME_ALPHA(0xff), hw->dma_regs + IDMA_OUT_CON);

			writel((fb->height << 16) | src_w_stride,
			       hw->dma_regs + IDMA_SRC_SIZE);
			writel((src_y << 16) | src_x,
			       hw->dma_regs + IDMA_SRC_OFFSET);
			size = (src_h << 16) | src_w;
			writel(size, hw->dma_regs + IDMA_IMG_SIZE);
			writel(lower_32_bits(dma_addr),
			       hw->dma_regs + IDMA_IN_BASE_ADDR_Y);
			if (is_afbc)
				writel(lower_32_bits(dma_addr),
				       hw->dma_regs + IDMA_IN_BASE_ADDR_C);
			else if (fb->format->is_yuv &&
				 fb->format->num_planes > 1 &&
				 fb->obj[1] == fb->obj[0] &&
				 fb->offsets[1] == 0)
				writel(lower_32_bits(dma_addr +
				       ALIGN(fb->pitches[0], 16) *
				       ALIGN(fb->height, 16) + 256),
				       hw->dma_regs + IDMA_IN_BASE_ADDR_C);
			else if (fb->format->num_planes > 1 && fb->obj[1])
				writel(lower_32_bits(exynos_drm_fb_dma_addr(fb, 1)),
				       hw->dma_regs + IDMA_IN_BASE_ADDR_C);
			else
				writel(0, hw->dma_regs + IDMA_IN_BASE_ADDR_C);
		}

		if (hw->dpp_regs) {
			u32 csc_type = 0;
			u32 csc_range = 0;
			u32 dpp_con;

			if (fb->format->is_yuv) {
				switch (state->base.color_encoding) {
				case DRM_COLOR_YCBCR_BT709:
					csc_type = 1;
					break;
				case DRM_COLOR_YCBCR_BT2020:
					csc_type = 2;
					break;
				case DRM_COLOR_YCBCR_BT601:
				default:
					csc_type = 0;
					break;
				}
				csc_range = (state->base.color_range ==
					     DRM_COLOR_YCBCR_FULL_RANGE) ? 1 : 0;
				dpp_con = DPP_IMG_FORMAT_YUV420_8P |
					  DPP_CSC_TYPE(csc_type) |
					  DPP_CSC_RANGE(csc_range) |
					  DPP_CSC_MODE(0);
			} else {
				dpp_con = (fb->format->has_alpha ? DPP_ALPHA_SEL : 0) |
					  DPP_IMG_FORMAT_ARGB8888;
			}

			writel(dpp_con, hw->dpp_regs + DPP_IN_CON);
			size = (src_h << 16) | src_w;
			writel(size, hw->dpp_regs + DPP_IMG_SIZE);

			if (hw == &ctx->wins[1]) {
				u32 dst_w = state->crtc.w ?: 1;
				u32 dst_h = state->crtc.h ?: 1;
				u32 h_ratio, v_ratio;
				int h_sc, v_sc, i, j, k;

				if (fb->format->is_yuv) {
					dst_w = max_t(u32, dst_w & ~1U, 2);
					dst_h = max_t(u32, dst_h & ~1U, 2);
				}
				h_ratio = ((u64)src_w << 20) / dst_w;
				v_ratio = ((u64)src_h << 20) / dst_h;

				if (h_ratio <= DPP_SC_RATIO_MAX)
					h_sc = 0;
				else if (h_ratio <= DPP_SC_RATIO_7_8)
					h_sc = 1;
				else if (h_ratio <= DPP_SC_RATIO_6_8)
					h_sc = 2;
				else if (h_ratio <= DPP_SC_RATIO_5_8)
					h_sc = 3;
				else if (h_ratio <= DPP_SC_RATIO_4_8)
					h_sc = 4;
				else if (h_ratio <= DPP_SC_RATIO_3_8)
					h_sc = 5;
				else
					h_sc = 6;

				if (v_ratio <= DPP_SC_RATIO_MAX)
					v_sc = 0;
				else if (v_ratio <= DPP_SC_RATIO_7_8)
					v_sc = 1;
				else if (v_ratio <= DPP_SC_RATIO_6_8)
					v_sc = 2;
				else if (v_ratio <= DPP_SC_RATIO_5_8)
					v_sc = 3;
				else if (v_ratio <= DPP_SC_RATIO_4_8)
					v_sc = 4;
				else if (v_ratio <= DPP_SC_RATIO_3_8)
					v_sc = 5;
				else
					v_sc = 6;

				writel((dst_h << 16) | dst_w,
				       hw->dpp_regs + DPP_SCALED_IMG_SIZE);
				writel(h_ratio & 0xffffff,
				       hw->dpp_regs + DPP_MAIN_H_RATIO);
				writel(v_ratio & 0xffffff,
				       hw->dpp_regs + DPP_MAIN_V_RATIO);

				if (ctx->last_h_sc != h_sc) {
					for (i = 0; i < 9; i++)
						for (j = 0; j < 8; j++)
							for (k = 0; k < 2; k++)
								writel(h_coef_8t[h_sc][i][j],
								       hw->dpp_regs + DPP_H_COEF(i, j, k));
					ctx->last_h_sc = h_sc;
				}
				if (ctx->last_v_sc != v_sc) {
					for (i = 0; i < 9; i++)
						for (j = 0; j < 4; j++)
							for (k = 0; k < 2; k++)
								writel(v_coef_4t[v_sc][i][j],
								       hw->dpp_regs + DPP_V_COEF(i, j, k));
					ctx->last_v_sc = v_sc;
				}
			}
		}
	}

	alpha = (state->base.alpha >> 8) & 0xff;

	if (state->base.pixel_blend_mode == DRM_MODE_BLEND_PIXEL_NONE ||
	    (!fb->format->has_alpha && alpha == 0xff)) {
		pd_func = DECON_PD_FUNC_COPY;
	} else if (state->base.pixel_blend_mode == DRM_MODE_BLEND_COVERAGE) {
		if (alpha == 0xff)
			win_ctrl1 = DECON_WIN_BND_COEF(DECON_BND_AF,
						       DECON_BND_1_M_AF,
						       DECON_BND_AF,
						       DECON_BND_1_M_AF);
		else
			win_ctrl1 = DECON_WIN_BND_COEF(DECON_BND_ALPHA_MULT,
						       DECON_BND_1_M_ALPHA_MULT,
						       DECON_BND_ALPHA_MULT,
						       DECON_BND_1_M_ALPHA_MULT);
	} else {
		if (alpha == 0xff)
			win_ctrl1 = DECON_WIN_BND_COEF(DECON_BND_ONE,
						       DECON_BND_1_M_AF,
						       DECON_BND_ONE,
						       DECON_BND_1_M_AF);
		else
			win_ctrl1 = DECON_WIN_BND_COEF(DECON_BND_PLANE_ALPHA0,
						       DECON_BND_1_M_ALPHA_MULT,
						       DECON_BND_PLANE_ALPHA0,
						       DECON_BND_1_M_ALPHA_MULT);
	}

	win_ctrl0 = DECON_WIN_ALPHA0_F(alpha) | DECON_WIN_FUNC_F(pd_func) |
		    DECON_WIN_ALPHA_MULT_AF;
	writel(win_ctrl0, ctx->regs + DECON_WIN_CONTROL_0(win));
	if (pd_func == DECON_PD_FUNC_USER_DEFINED)
		writel(win_ctrl1, ctx->regs + DECON_WIN_CONTROL_1(win));

	{
		u32 win_w = state->crtc.w;
		u32 win_h = state->crtc.h;

		if (!is_colormap && fb->format->is_yuv) {
			win_w = max_t(u32, win_w & ~1U, 2);
			win_h = max_t(u32, win_h & ~1U, 2);
		}
		writel(DECON_WIN_POS(state->crtc.x, state->crtc.y),
		       ctx->regs + DECON_WIN_START_POSITION(win));
		writel(DECON_WIN_POS(state->crtc.x + win_w - 1,
				     state->crtc.y + win_h - 1),
		       ctx->regs + DECON_WIN_END_POSITION(win));
	}

	if (!is_colormap)
		decon9610_update_bits(ctx, DECON_DATA_PATH_CONTROL_1,
				      DECON_WIN_CHMAP_MASK(win),
				      DECON_WIN_CHMAP_F(win, hw->ch_id));
	decon9610_update_bits(ctx, DECON_DATA_PATH_CONTROL_0,
			      DECON_WIN_MAPCOLOR_EN_F(win) | DECON_WIN_EN_F(win),
			      (is_colormap ? DECON_WIN_MAPCOLOR_EN_F(win) : 0) |
			      DECON_WIN_EN_F(win));
}

static void decon9610_update_plane(struct exynos_drm_crtc *crtc,
				   struct exynos_drm_plane *plane)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	unsigned int win = plane->index;
	int new_ch[DECON9610_MAX_WINDOWS];
	unsigned int i;

	if (ctx->suspended || win >= ctx->num_wins)
		return;

	decon9610_assign_channels(ctx, new_ch);

	for (i = 0; i < ctx->num_wins; i++) {
		struct drm_plane_state *ps = ctx->planes[i].base.state;
		bool is_colormap;
		int hw_win;

		if (!ps || !ps->crtc || !ps->fb) {
			ctx->win_ch[i] = -1;
			ctx->plane_hw_win[i] = -1;
			continue;
		}
		is_colormap = (ps->fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP);
		if (!is_colormap && new_ch[i] < 0) {
			ctx->win_ch[i] = -1;
			ctx->plane_hw_win[i] = -1;
			continue;
		}

		hw_win = min_t(unsigned int, ps->normalized_zpos,
			       ctx->num_wins - 1);
		if (i == win || new_ch[i] != ctx->win_ch[i] ||
		    hw_win != ctx->plane_hw_win[i])
			decon9610_program_plane(ctx, i, hw_win,
						is_colormap ? 0 : new_ch[i]);
		ctx->win_ch[i] = new_ch[i];
		ctx->plane_hw_win[i] = hw_win;
	}
}

static void decon9610_disable_plane(struct exynos_drm_crtc *crtc,
				    struct exynos_drm_plane *plane)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	unsigned int win = plane->index;

	if (ctx->suspended || win >= ctx->num_wins)
		return;

	ctx->win_ch[win] = -1;
	ctx->plane_hw_win[win] = -1;
}

static void decon9610_atomic_begin(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	u32 val;

	if (ctx->suspended)
		return;

	readl_poll_timeout_atomic(ctx->regs + DECON_SHADOW_REG_UPDATE_REQ, val,
				  !val, 100, 50000);

	if (ctx->i80_mode)
		decon9610_update_bits(ctx, DECON_HW_SW_TRIG_CONTROL,
				      DECON_HW_TRIG_EN | DECON_HW_TRIG_MASK,
				      DECON_HW_TRIG_MASK);
}

static void decon9610_atomic_flush(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	bool has_win;

	if (ctx->suspended)
		return;

	{
		unsigned int active_hw = 0, used_ch = 0;
		unsigned int i, c;

		for (i = 0; i < ctx->num_wins; i++) {
			struct drm_plane_state *ps = ctx->planes[i].base.state;

			if (ps && ps->crtc && ps->fb && ctx->plane_hw_win[i] >= 0) {
				active_hw |= BIT(ctx->plane_hw_win[i]);
				if (ctx->win_ch[i] >= 0)
					used_ch |= BIT(ctx->win_ch[i]);
			}
		}
		for (i = 0; i < ctx->num_wins; i++) {
			if (!(active_hw & BIT(i))) {
				decon9610_update_bits(ctx,
						      DECON_DATA_PATH_CONTROL_0,
						      DECON_WIN_EN_F(i), 0);
				for (c = 0; c < ctx->num_wins; c++) {
					if (!(used_ch & BIT(c))) {
						used_ch |= BIT(c);
						decon9610_update_bits(ctx,
								      DECON_DATA_PATH_CONTROL_1,
								      DECON_WIN_CHMAP_MASK(i),
								      DECON_WIN_CHMAP_F(i, c));
						break;
					}
				}
			}
		}
	}

	has_win = !!(readl(ctx->regs + DECON_DATA_PATH_CONTROL_0) & 0x3333);

	writel(DECON_SHADOW_REG_UPDATE_GLOBAL | DECON_SHADOW_REG_UPDATE_ALL_WIN,
	       ctx->regs + DECON_SHADOW_REG_UPDATE_REQ);

	{
		const struct drm_display_mode *mode = &crtc->base.state->adjusted_mode;
		struct bts_decon_info decon_info = {
			.vclk = mode->clock ?: 148500,
			.lcd_w = mode->hdisplay ?: 1080,
			.lcd_h = mode->vdisplay ?: 2340,
		};
		struct bts_bw bw;
		int i;

		for (i = 0; i < min(ctx->num_wins, BTS_DPP_MAX); i++) {
			struct drm_plane_state *ps = ctx->planes[i].base.state;

			if (!ps || !ps->crtc || !ps->fb ||
			    ps->fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP)
				continue;
			decon_info.dpp[i].used = true;
			decon_info.dpp[i].bpp = ps->fb->format->cpp[0] * 8;
			decon_info.dpp[i].src_w = ps->src_w >> 16;
			decon_info.dpp[i].src_h = ps->src_h >> 16;
			decon_info.dpp[i].dst.x1 = ps->crtc_x;
			decon_info.dpp[i].dst.x2 = ps->crtc_x + ps->crtc_w;
			decon_info.dpp[i].dst.y1 = ps->crtc_y;
			decon_info.dpp[i].dst.y2 = ps->crtc_y + ps->crtc_h;
		}
		bw.peak = 0;
		bw.read = bts_calc_bw(BTS_BW_DECON0, &decon_info);
		bw.write = 0;
		if (bw.read != ctx->last_bw.read ||
		    bw.write != ctx->last_bw.write ||
		    bw.peak != ctx->last_bw.peak) {
			ctx->last_bw = bw;
			bts_update_bw(BTS_BW_DECON0, bw);
		}
	}

	if (ctx->i80_mode && (has_win || crtc->base.state->active))
		decon9610_update_bits(ctx, DECON_HW_SW_TRIG_CONTROL,
				      DECON_HW_TRIG_EN | DECON_HW_TRIG_MASK,
				      DECON_HW_TRIG_EN);

	if (crtc->base.state->active && has_win) {
		exynos_crtc_handle_event(ctx->crtc);
	} else if (crtc->base.state->event) {
		struct drm_pending_vblank_event *event = crtc->base.state->event;
		unsigned long flags;

		crtc->base.state->event = NULL;
		spin_lock_irqsave(&crtc->base.dev->event_lock, flags);
		drm_crtc_send_vblank_event(&crtc->base, event);
		spin_unlock_irqrestore(&crtc->base.dev->event_lock, flags);
	}
}

static void decon9610_wait_for_flip_done(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	u32 val;

	if (ctx->suspended)
		return;

	if (readl_poll_timeout(ctx->regs + DECON_SHADOW_REG_UPDATE_REQ,
			       val, val == 0, 100, 300000)) {
		unsigned int i;

		dev_warn(ctx->dev,
			 "shadow update req timeout (0x%x) gctl=0x%x dp0=0x%x dp1=0x%x act_dp0=0x%x act_dp1=0x%x trig=0x%x int=0x%x ext=0x%x te=0x%x\n",
			 val,
			 readl(ctx->regs + DECON_GLOBAL_CONTROL),
			 readl(ctx->regs + DECON_DATA_PATH_CONTROL_0),
			 readl(ctx->regs + DECON_DATA_PATH_CONTROL_1),
			 readl(ctx->regs + 0x7000 + DECON_DATA_PATH_CONTROL_0),
			 readl(ctx->regs + 0x7000 + DECON_DATA_PATH_CONTROL_1),
			 readl(ctx->regs + DECON_HW_SW_TRIG_CONTROL),
			 readl(ctx->regs + DECON_INTERRUPT_PENDING),
			 readl(ctx->regs + 0x0050),
			 readl(ctx->regs + 0x0078));
		for (i = 0; i < ctx->num_wins; i++) {
			struct exynos9610_dpp_win *hw = &ctx->wins[i];

			if (hw->dma_regs || hw->dpp_regs)
				dev_warn(ctx->dev,
					 "ch%u: idma_en=0x%x dpp_en=0x%x idma_err=0x%x dpp_err=0x%x incon=0x%x src=0x%x off=0x%x img=0x%x sc=0x%x w%u=0x%x..0x%x\n",
					 hw->ch_id,
					 hw->dma_regs ? readl(hw->dma_regs + IDMA_ENABLE) : 0,
					 hw->dpp_regs ? readl(hw->dpp_regs + DPP_ENABLE) : 0,
					 hw->dma_regs ? readl(hw->dma_regs + 0x0870) : 0,
					 hw->dpp_regs ? readl(hw->dpp_regs + 0x0d08) : 0,
					 hw->dma_regs ? readl(hw->dma_regs + IDMA_IN_CON) : 0,
					 hw->dma_regs ? readl(hw->dma_regs + IDMA_SRC_SIZE) : 0,
					 hw->dma_regs ? readl(hw->dma_regs + IDMA_SRC_OFFSET) : 0,
					 hw->dma_regs ? readl(hw->dma_regs + IDMA_IMG_SIZE) : 0,
					 hw->dpp_regs ? readl(hw->dpp_regs + DPP_SCALED_IMG_SIZE) : 0,
					 i,
					 readl(ctx->regs + DECON_WIN_START_POSITION(i)),
					 readl(ctx->regs + DECON_WIN_END_POSITION(i)));
		}
		if (readl(ctx->regs + 0x0050) & BIT(4))
			writel(BIT(4), ctx->regs + 0x0050);
	}
}

static int decon9610_atomic_check(struct exynos_drm_crtc *crtc,
				  struct drm_crtc_state *state)
{
	struct exynos9610_decon *ctx = crtc->ctx;
	unsigned int afbc_cnt = 0, vg_cnt = 0, i;

	for (i = 0; i < ctx->num_wins; i++) {
		struct drm_plane *plane = &ctx->planes[i].base;
		struct drm_plane_state *ps;
		u32 src_x, src_y, src_w, src_h;
		bool is_afbc, is_vg;

		if (!(state->plane_mask & drm_plane_mask(plane)))
			continue;

		ps = drm_atomic_get_new_plane_state(state->state, plane);
		if (!ps || !ps->fb)
			continue;

		if (ps->fb->modifier == DRM_FORMAT_MOD_SAMSUNG_COLORMAP)
			continue;

		src_x = ps->src_x >> 16;
		src_y = ps->src_y >> 16;
		src_w = ps->src_w >> 16;
		src_h = ps->src_h >> 16;

		if (src_w < 16 || src_h < 8 || ps->crtc_w < 16 || ps->crtc_h < 8)
			return -EINVAL;
		if (ps->fb->format->is_yuv && ((src_x | src_y | src_w | src_h) & 1))
			return -EINVAL;
		if (src_w > ps->crtc_w * 2 || src_h > ps->crtc_h * 2)
			return -EINVAL;
		if (src_w * 8 < ps->crtc_w || src_h * 8 < ps->crtc_h)
			return -EINVAL;

		is_afbc = ps->fb->modifier != DRM_FORMAT_MOD_LINEAR;
		is_vg = ps->fb->format->is_yuv ||
			src_w != ps->crtc_w ||
			src_h != ps->crtc_h;

		if (is_afbc && is_vg)
			return -EINVAL;
		if (is_afbc && ++afbc_cnt > 1)
			return -EINVAL;
		if (is_vg && ++vg_cnt > 1)
			return -EINVAL;
	}

	return 0;
}

static void decon9610_te_handler(struct exynos_drm_crtc *crtc)
{
	struct exynos9610_decon *ctx = crtc->ctx;

	if (ctx->drm_dev && ctx->i80_mode && ctx->vblank_enabled)
		drm_crtc_handle_vblank(&crtc->base);
}

static const struct exynos_drm_crtc_ops decon9610_crtc_ops = {
	.atomic_enable = decon9610_atomic_enable,
	.atomic_disable = decon9610_atomic_disable,
	.atomic_check = decon9610_atomic_check,
	.enable_vblank = decon9610_enable_vblank,
	.disable_vblank = decon9610_disable_vblank,
	.update_plane = decon9610_update_plane,
	.disable_plane = decon9610_disable_plane,
	.atomic_begin = decon9610_atomic_begin,
	.atomic_flush = decon9610_atomic_flush,
	.wait_for_flip_done = decon9610_wait_for_flip_done,
	.te_handler = decon9610_te_handler,
};

static irqreturn_t decon9610_te_irq_handler(int irq, void *dev_id)
{
	struct exynos9610_decon *ctx = dev_id;

	if (ctx->suspended)
		return IRQ_HANDLED;

	if (ctx->drm_dev && ctx->crtc)
		exynos_drm_crtc_te_handler(&ctx->crtc->base);

	return IRQ_HANDLED;
}

static irqreturn_t decon9610_irq_handler(int irq, void *dev_id)
{
	struct exynos9610_decon *ctx = dev_id;
	u32 val, ext;

	if (ctx->suspended)
		return IRQ_NONE;

	val = readl(ctx->regs + DECON_INTERRUPT_PENDING);
	ext = readl(ctx->regs + DECON_INTERRUPT_PENDING_EXT);
	if (!val && !ext)
		return IRQ_NONE;

	if (val)
		writel(val, ctx->regs + DECON_INTERRUPT_PENDING);
	if (ext)
		writel(ext, ctx->regs + DECON_INTERRUPT_PENDING_EXT);

	if (ctx->drm_dev && !ctx->i80_mode && (val & DECON_INT_FRAME_START_PEND))
		drm_crtc_handle_vblank(&ctx->crtc->base);

	return IRQ_HANDLED;
}

static int decon9610_bind(struct device *dev, struct device *master, void *data)
{
	struct exynos9610_decon *ctx = dev_get_drvdata(dev);
	struct drm_device *drm_dev = data;
	int i, ret;

	ctx->drm_dev = drm_dev;

	for (i = 0; i < ctx->num_wins; i++) {
		struct exynos_drm_plane_config *cfg = &ctx->plane_configs[i];

		cfg->zpos = i;
		cfg->type = decon9610_win_types[i];
		cfg->pixel_formats = decon9610_vg_formats;
		cfg->num_pixel_formats = ARRAY_SIZE(decon9610_vg_formats);
		cfg->modifiers = decon9610_gf_modifiers;
		cfg->capabilities = EXYNOS_DRM_PLANE_CAP_PIX_BLEND |
				    EXYNOS_DRM_PLANE_CAP_WIN_BLEND |
				    EXYNOS_DRM_PLANE_CAP_ZPOS |
				    EXYNOS_DRM_PLANE_CAP_AFBC |
				    EXYNOS_DRM_PLANE_CAP_SCALE;
		ret = exynos_plane_init(drm_dev, &ctx->planes[i], i, cfg);
		if (ret)
			return ret;

		drm_plane_create_color_properties(&ctx->planes[i].base,
						  BIT(DRM_COLOR_YCBCR_BT601) |
						  BIT(DRM_COLOR_YCBCR_BT709) |
						  BIT(DRM_COLOR_YCBCR_BT2020),
						  BIT(DRM_COLOR_YCBCR_LIMITED_RANGE) |
						  BIT(DRM_COLOR_YCBCR_FULL_RANGE),
						  DRM_COLOR_YCBCR_BT709,
						  DRM_COLOR_YCBCR_LIMITED_RANGE);
	}

	ctx->crtc = exynos_drm_crtc_create(drm_dev, &ctx->planes[0].base,
					   EXYNOS_DISPLAY_TYPE_LCD,
					   &decon9610_crtc_ops, ctx);
	if (IS_ERR(ctx->crtc))
		return PTR_ERR(ctx->crtc);

	return exynos_drm_register_dma(drm_dev, dev, NULL);
}

static void decon9610_unbind(struct device *dev, struct device *master,
			     void *data)
{
	struct exynos9610_decon *ctx = dev_get_drvdata(dev);
	struct drm_device *drm_dev = data;

	exynos_drm_unregister_dma(drm_dev, dev, NULL);
	ctx->drm_dev = NULL;
}

static const struct component_ops decon9610_component_ops = {
	.bind = decon9610_bind,
	.unbind = decon9610_unbind,
};

static int decon9610_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct exynos9610_decon *ctx;
	struct device_node *dpp_np;
	int i, irq, ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->dev = dev;
	ctx->suspended = true;
	for (i = 0; i < DECON9610_MAX_WINDOWS; i++) {
		ctx->win_ch[i] = -1;
		ctx->plane_hw_win[i] = -1;
	}
	spin_lock_init(&ctx->reg_lock);

	ctx->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(ctx->regs))
		return PTR_ERR(ctx->regs);

	ctx->aclk = devm_clk_get_optional(dev, "decon");
	if (IS_ERR(ctx->aclk))
		return PTR_ERR(ctx->aclk);

	ctx->disp_ss = syscon_regmap_lookup_by_phandle(dev->of_node,
						       "samsung,disp-sysreg");
	if (IS_ERR(ctx->disp_ss))
		ctx->disp_ss = NULL;

	for (i = 0; i < DECON9610_MAX_WINDOWS; i++) {
		dpp_np = of_parse_phandle(dev->of_node, "samsung,dpp", i);
		if (!dpp_np)
			break;
		ctx->wins[i].dma_regs = devm_of_iomap(dev, dpp_np, 0, NULL);
		if (IS_ERR(ctx->wins[i].dma_regs))
			ctx->wins[i].dma_regs = NULL;
		ctx->wins[i].dpp_regs = devm_of_iomap(dev, dpp_np, 1, NULL);
		if (IS_ERR(ctx->wins[i].dpp_regs))
			ctx->wins[i].dpp_regs = NULL;
		if (i == 0 && !ctx->dma_common) {
			ctx->dma_common = devm_of_iomap(dev, dpp_np, 2, NULL);
			if (IS_ERR(ctx->dma_common))
				ctx->dma_common = NULL;
		}
		ctx->wins[i].ch_id = decon9610_win_ch_map[i];
		of_node_put(dpp_np);
	}
	if (!i) {
		static const u32 dma_off[DECON9610_MAX_WINDOWS] = {
			0x4000, 0x3000, 0x1000, 0x2000,
		};
		static const u32 dpp_off[DECON9610_MAX_WINDOWS] = {
			0x5000, 0x6000, 0x1000, 0x2000,
		};
		void __iomem *dma_base, *dpp_base;

		dma_base = devm_platform_ioremap_resource_byname(pdev, "dma");
		dpp_base = devm_platform_ioremap_resource_byname(pdev, "dpp");
		if (!IS_ERR(dma_base) && !IS_ERR(dpp_base)) {
			ctx->dma_common = dma_base;
			for (i = 0; i < DECON9610_MAX_WINDOWS; i++) {
				ctx->wins[i].dma_regs = dma_base + dma_off[i];
				ctx->wins[i].dpp_regs = dpp_base + dpp_off[i];
				ctx->wins[i].ch_id = decon9610_win_ch_map[i];
			}
		}
	}
	ctx->num_wins = max(i, 1);
	if (!i)
		ctx->wins[0].ch_id = decon9610_win_ch_map[0];

	irq = platform_get_irq_byname_optional(pdev, "done");
	if (irq <= 0)
		irq = platform_get_irq_optional(pdev, 0);
	if (irq > 0) {
		ctx->done_irq = irq;
		ret = devm_request_irq(dev, irq, decon9610_irq_handler,
				       IRQF_NO_AUTOEN, dev_name(dev), ctx);
		if (ret)
			return ret;
	}

	irq = platform_get_irq_byname_optional(pdev, "te");
	if (irq > 0) {
		ctx->te_irq = irq;
		ret = devm_request_irq(dev, irq, decon9610_te_irq_handler,
				       IRQF_TRIGGER_RISING | IRQF_NO_AUTOEN,
				       dev_name(dev), ctx);
		if (ret)
			return ret;
	}

	exynos_pm_qos_add_request(&ctx->disp_qos, PM_QOS_DISPLAY_THROUGHPUT, 0);
	platform_set_drvdata(pdev, ctx);
	devm_pm_runtime_enable(dev);

	return component_add(dev, &decon9610_component_ops);
}

static void decon9610_remove(struct platform_device *pdev)
{
	struct exynos9610_decon *ctx = platform_get_drvdata(pdev);

	component_del(&pdev->dev, &decon9610_component_ops);
	if (ctx)
		exynos_pm_qos_remove_request(&ctx->disp_qos);
}

static const struct of_device_id decon9610_of_match[] = {
	{ .compatible = "samsung,exynos9610-decon" },
	{  }
};
MODULE_DEVICE_TABLE(of, decon9610_of_match);

struct platform_driver exynos9610_decon_driver = {
	.probe = decon9610_probe,
	.remove = decon9610_remove,
	.driver = {
		.name = "exynos9610-decon",
		.of_match_table = decon9610_of_match,
	},
};
