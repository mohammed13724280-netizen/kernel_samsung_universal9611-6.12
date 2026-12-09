// SPDX-License-Identifier: GPL-2.0-only

#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/firmware/samsung/exynos-acpm-protocol.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#define G3D_PLL_LOCKTIME	0x0000
#define G3D_SW_USER		0x0100
#define G3D_PLL_CON0		0x0120
#define G3D_MUX_BUSD		0x1004

#define PLL_ENABLE		BIT(31)
#define PLL_STABLE		BIT(29)
#define PLL_OUT_SEL		BIT(4)
#define PLL_MUX_BUSY		BIT(7)
#define PLL_M_MASK		GENMASK(25, 16)
#define PLL_P_MASK		GENMASK(13, 8)
#define PLL_S_MASK		GENMASK(2, 0)

#define SW_USER_SEL		BIT(4)
#define SW_USER_BUSY		BIT(7)
#define MUX_BUSD_SEL		BIT(0)
#define MUX_BUSD_BUSY		BIT(16)

#define G3D_FIN_HZ		26000000UL
#define G3D_PFD_MIN_HZ		2000000UL
#define G3D_PFD_MAX_HZ		8000000UL
#define G3D_VCO_MIN_HZ		600000000UL
#define G3D_VCO_MAX_HZ		1200000000UL
#define G3D_LOCK_CYCLES		150

#define G3D_BUCK5_REG		0x21
#define G3D_BUCK_MIN_UV		300000U
#define G3D_BUCK_STEP_UV	6250U
#define G3D_PMIC_CHAN		2
#define G3D_PMIC_TYPE		1

struct g3d_opp_entry {
	unsigned long hz;
	unsigned int uv;
};

static const struct g3d_opp_entry g3d_default_opps[] = {
	{ 156000000UL, 600000 },
	{ 260000000UL, 625000 },
	{ 338000000UL, 650000 },
	{ 385000000UL, 662500 },
	{ 455000000UL, 700000 },
	{ 546000000UL, 737500 },
	{ 572000000UL, 750000 },
	{ 683000000UL, 787500 },
	{ 764000000UL, 825000 },
	{ 845000000UL, 875000 },
	{ 949000000UL, 925000 },
	{ 1053000000UL, 975000 },
};

struct exynos9610_g3d_clk {
	struct device *dev;
	void __iomem *base;
	struct acpm_handle *acpm;
	struct clk_hw hw;
	struct mutex lock;
	unsigned long cur_hz;
	unsigned int cur_uv;
};

static inline struct exynos9610_g3d_clk *to_g3d_clk(struct clk_hw *hw)
{
	return container_of(hw, struct exynos9610_g3d_clk, hw);
}

static unsigned long g3d_pll_rate(u32 con0)
{
	u32 m = FIELD_GET(PLL_M_MASK, con0);
	u32 p = FIELD_GET(PLL_P_MASK, con0);
	u32 s = FIELD_GET(PLL_S_MASK, con0);

	if (!p || !(con0 & PLL_ENABLE))
		return G3D_FIN_HZ;

	return div64_u64((u64)G3D_FIN_HZ * m, (u64)p << s);
}

static bool g3d_find_pms(unsigned long target_hz, u32 *m_out, u32 *p_out,
			 u32 *s_out, unsigned long *actual_hz)
{
	unsigned long best_hz = 0;
	unsigned long best_diff = ULONG_MAX;
	u32 best_m = 0, best_p = 0, best_s = 0;
	u32 p, s;

	for (p = 4; p <= 13; p++) {
		unsigned long pfd = G3D_FIN_HZ / p;

		if (pfd < G3D_PFD_MIN_HZ || pfd > G3D_PFD_MAX_HZ)
			continue;

		for (s = 0; s <= 6; s++) {
			unsigned long vco = target_hz << s;
			unsigned long hz, diff;
			u32 m;

			if (vco < G3D_VCO_MIN_HZ || vco > G3D_VCO_MAX_HZ)
				continue;

			m = DIV_ROUND_CLOSEST(vco, pfd);
			if (m < 64 || m > 1023)
				continue;

			hz = div64_u64((u64)G3D_FIN_HZ * m, (u64)p << s);
			diff = hz > target_hz ? hz - target_hz : target_hz - hz;
			if (diff < best_diff) {
				best_diff = diff;
				best_hz = hz;
				best_m = m;
				best_p = p;
				best_s = s;
				if (!diff)
					goto found;
			}
		}
	}

	if (!best_p)
		return false;

found:
	*m_out = best_m;
	*p_out = best_p;
	*s_out = best_s;
	*actual_hz = best_hz;
	return true;
}

static unsigned int g3d_uv_for_hz(unsigned long hz)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(g3d_default_opps); i++) {
		if (hz <= g3d_default_opps[i].hz)
			return g3d_default_opps[i].uv;
	}

	return g3d_default_opps[ARRAY_SIZE(g3d_default_opps) - 1].uv;
}

static int g3d_set_voltage(struct exynos9610_g3d_clk *g3d, unsigned int uv)
{
	const struct acpm_pmic_ops *ops;
	u8 val;
	int ret;

	if (!g3d->acpm || uv == g3d->cur_uv)
		return 0;

	if (uv < G3D_BUCK_MIN_UV)
		uv = G3D_BUCK_MIN_UV;

	val = DIV_ROUND_UP(uv - G3D_BUCK_MIN_UV, G3D_BUCK_STEP_UV);
	ops = &g3d->acpm->ops.pmic_ops;
	ret = ops->write_reg(g3d->acpm, G3D_PMIC_CHAN, G3D_PMIC_TYPE,
			     G3D_BUCK5_REG, 0, val);
	if (!ret) {
		if (uv > g3d->cur_uv)
			usleep_range(150, 250);
		g3d->cur_uv = G3D_BUCK_MIN_UV + val * G3D_BUCK_STEP_UV;
	}

	return ret;
}

static int g3d_relock_pll(struct exynos9610_g3d_clk *g3d, u32 m, u32 p, u32 s)
{
	u32 val, con0;
	int ret;

	val = readl(g3d->base + G3D_SW_USER);
	val &= ~SW_USER_SEL;
	writel(val, g3d->base + G3D_SW_USER);
	ret = readl_poll_timeout_atomic(g3d->base + G3D_SW_USER, val,
					!(val & SW_USER_BUSY), 1, 1000);
	if (ret) {
		dev_err(g3d->dev, "G3D SW_USER mux busy timeout\n");
		return ret;
	}

	val = readl(g3d->base + G3D_MUX_BUSD);
	val |= MUX_BUSD_SEL;
	writel(val, g3d->base + G3D_MUX_BUSD);
	ret = readl_poll_timeout_atomic(g3d->base + G3D_MUX_BUSD, val,
					!(val & MUX_BUSD_BUSY), 1, 1000);
	if (ret) {
		dev_err(g3d->dev, "G3D MUX_BUSD switch to SW_USER timeout\n");
		return ret;
	}

	val = readl(g3d->base + G3D_PLL_CON0);
	val &= ~PLL_OUT_SEL;
	writel(val, g3d->base + G3D_PLL_CON0);
	ret = readl_poll_timeout_atomic(g3d->base + G3D_PLL_CON0, val,
					!(val & PLL_MUX_BUSY), 1, 1000);
	if (ret) {
		dev_err(g3d->dev, "PLL_G3D bypass mux busy timeout\n");
		return ret;
	}

	val &= ~PLL_ENABLE;
	writel(val, g3d->base + G3D_PLL_CON0);
	usleep_range(20, 40);

	writel(p * G3D_LOCK_CYCLES, g3d->base + G3D_PLL_LOCKTIME);

	con0 = PLL_ENABLE | PLL_OUT_SEL |
	       FIELD_PREP(PLL_M_MASK, m) |
	       FIELD_PREP(PLL_P_MASK, p) |
	       FIELD_PREP(PLL_S_MASK, s);
	writel(con0, g3d->base + G3D_PLL_CON0);
	ret = readl_poll_timeout_atomic(g3d->base + G3D_PLL_CON0, val,
					val & PLL_STABLE, 1, 300);
	if (ret) {
		dev_err(g3d->dev, "PLL_G3D lock timeout (m=%u p=%u s=%u)\n", m, p, s);
		return ret;
	}

	val = readl(g3d->base + G3D_MUX_BUSD);
	val &= ~MUX_BUSD_SEL;
	writel(val, g3d->base + G3D_MUX_BUSD);
	ret = readl_poll_timeout_atomic(g3d->base + G3D_MUX_BUSD, val,
					!(val & MUX_BUSD_BUSY), 1, 1000);
	if (ret) {
		dev_err(g3d->dev, "G3D MUX_BUSD switch to PLL timeout\n");
		return ret;
	}

	return 0;
}

static unsigned long g3d_clk_recalc_rate(struct clk_hw *hw,
					 unsigned long parent_rate)
{
	struct exynos9610_g3d_clk *g3d = to_g3d_clk(hw);

	return g3d_pll_rate(readl(g3d->base + G3D_PLL_CON0));
}

static int g3d_clk_determine_rate(struct clk_hw *hw,
				  struct clk_rate_request *req)
{
	u32 m, p, s;
	unsigned long actual;

	if (!g3d_find_pms(req->rate, &m, &p, &s, &actual))
		return -EINVAL;

	req->rate = actual;
	return 0;
}

static int g3d_clk_set_rate(struct clk_hw *hw, unsigned long rate,
			    unsigned long parent_rate)
{
	struct exynos9610_g3d_clk *g3d = to_g3d_clk(hw);
	unsigned long actual;
	unsigned int target_uv;
	u32 m, p, s;
	int ret;

	if (!g3d_find_pms(rate, &m, &p, &s, &actual))
		return -EINVAL;

	target_uv = g3d_uv_for_hz(rate);

	mutex_lock(&g3d->lock);

	bool same_rate = actual == g3d->cur_hz;

	if (target_uv > g3d->cur_uv) {
		ret = g3d_set_voltage(g3d, target_uv);
		if (ret)
			goto out;
	}

	if (!same_rate) {
		ret = g3d_relock_pll(g3d, m, p, s);
		if (ret)
			goto out;
		g3d->cur_hz = actual;
	} else {
		ret = 0;
	}

	if (target_uv < g3d->cur_uv) {
		int vret = g3d_set_voltage(g3d, target_uv);

		if (vret)
			dev_warn(g3d->dev, "failed to lower G3D voltage to %u uV: %d\n",
				 target_uv, vret);
	}

out:
	mutex_unlock(&g3d->lock);
	return ret;
}

static const struct clk_ops exynos9610_g3d_clk_ops = {
	.recalc_rate = g3d_clk_recalc_rate,
	.determine_rate = g3d_clk_determine_rate,
	.set_rate = g3d_clk_set_rate,
};

static int exynos9610_g3d_clk_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct exynos9610_g3d_clk *g3d;
	struct clk_init_data init = {};
	struct device_node *pmic_np;
	int ret;

	g3d = devm_kzalloc(dev, sizeof(*g3d), GFP_KERNEL);
	if (!g3d)
		return -ENOMEM;

	g3d->dev = dev;
	mutex_init(&g3d->lock);

	g3d->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(g3d->base))
		return PTR_ERR(g3d->base);

	pmic_np = of_parse_phandle(dev->of_node, "samsung,pmic", 0);
	if (!pmic_np)
		pmic_np = of_find_compatible_node(NULL, NULL,
						  "samsung,s2mpu09-pmic");
	if (pmic_np) {
		g3d->acpm = devm_acpm_get_by_node(dev, pmic_np->parent);
		of_node_put(pmic_np);
		if (IS_ERR(g3d->acpm)) {
			if (PTR_ERR(g3d->acpm) == -EPROBE_DEFER)
				return -EPROBE_DEFER;
			dev_warn(dev, "ACPM lookup failed (%ld); G3D voltage scaling disabled\n",
				 PTR_ERR(g3d->acpm));
			g3d->acpm = NULL;
		}
	}

	g3d->cur_hz = g3d_pll_rate(readl(g3d->base + G3D_PLL_CON0));
	g3d->cur_uv = g3d_uv_for_hz(g3d->cur_hz);
	if (g3d->acpm && g3d->acpm->ops.pmic_ops.read_reg) {
		u8 b5_val = 0;

		ret = g3d->acpm->ops.pmic_ops.read_reg(g3d->acpm, G3D_PMIC_CHAN,
						       G3D_PMIC_TYPE,
						       G3D_BUCK5_REG, 0,
						       &b5_val);
		if (!ret)
			g3d->cur_uv = G3D_BUCK_MIN_UV + b5_val * G3D_BUCK_STEP_UV;
	}

	init.name = "g3d_pll";
	init.ops = &exynos9610_g3d_clk_ops;
	g3d->hw.init = &init;

	ret = devm_clk_hw_register(dev, &g3d->hw);
	if (ret)
		return dev_err_probe(dev, ret, "failed to register g3d_pll\n");

	ret = devm_of_clk_add_hw_provider(dev, of_clk_hw_simple_get, &g3d->hw);
	if (ret)
		return dev_err_probe(dev, ret,
				     "failed to add g3d clock provider\n");

	dev_info(dev, "Exynos 9610 G3D PLL at %lu Hz\n", g3d->cur_hz);
	return 0;
}

static const struct of_device_id exynos9610_g3d_clk_of_match[] = {
	{ .compatible = "samsung,exynos9610-g3d-clk" },
	{  }
};
MODULE_DEVICE_TABLE(of, exynos9610_g3d_clk_of_match);

static struct platform_driver exynos9610_g3d_clk_driver = {
	.probe = exynos9610_g3d_clk_probe,
	.driver = {
		.name = "exynos9610-g3d-clk",
		.of_match_table = exynos9610_g3d_clk_of_match,
	},
};
module_platform_driver(exynos9610_g3d_clk_driver);

MODULE_DESCRIPTION("Exynos 9610/9611 G3D PLL and voltage scaling driver");
MODULE_LICENSE("GPL");
