// SPDX-License-Identifier: GPL-2.0

#include <linux/arm-smccc.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define PMU_G3D_CONFIGURATION	0x4060
#define PMU_G3D_STATUS		0x4064
#define PMU_CLKSTOP_OPEN	0x13cc
#define PMU_FORCE_AUTOCLKGATE	0x144c
#define PMU_CLKSTOP		0x148c
#define PMU_DISABLE_PLL		0x14cc
#define PMU_RESET_LOGIC		0x150c
#define PMU_MEMORY		0x154c
#define PMU_RESET_CMU		0x158c
#define PMU_LPI_RESIDUAL	0x160c

#define CMU_G3D_QCH_G3D		0x301c
#define CMU_G3D_PLL_CON0	0x0120

#define G3D_ON_MASK		0xfu
#define G3D_OFF_QCH		0x2u
#define G3D_ON_QCH		0x6u

#define G3D_POLL_LOOPS		100
#define G3D_POLL_US		100

static bool allow_power_off = true;
module_param(allow_power_off, bool, 0644);
MODULE_PARM_DESC(allow_power_off, "Allow G3D power domain off/on transitions");

enum g3d_block {
	G3D_BLK_CMU,
	G3D_BLK_CMU_PWR,
};

struct g3d_reg {
	void __iomem *base;
	u32 off;
	enum g3d_block blk;
	u32 val;
};

#define EXYNOS_SMC_PREPARE_PD_ONOFF	0x82000410
#define EXYNOS_PD_GET_IN_PD_DOWN	0
#define EXYNOS_PD_WAKEUP_PD_DOWN	1
#define G3D_TZPC_ADDR			0x11410204

static long g3d_tz_smc(u32 op)
{
	struct arm_smccc_res res;

	arm_smccc_smc(EXYNOS_SMC_PREPARE_PD_ONOFF, op, G3D_TZPC_ADDR, 0,
		      0, 0, 0, 0, &res);

	return (long)res.a0;
}

static void __iomem *pmu;
static void __iomem *cmu_g3d;
static void __iomem *cmu_pwr;
static struct dentry *g3d_debugfs;
static DEFINE_MUTEX(g3d_lock);
static bool g3d_is_off;

static struct g3d_reg g3d_saved[] = {
	{ .off = 0x0000 },
	{ .off = 0x0100 },
	{ .off = 0x0124 },
	{ .off = 0x0128 },
	{ .off = 0x0130 },
	{ .off = 0x0120 },
	{ .off = 0x0800 },
	{ .off = 0x0820 },
	{ .off = 0x1004 },
	{ .off = 0x1804 },
	{ .off = 0x3010 },
	{ .off = 0x3014 },
	{ .off = 0x3018 },
	{ .off = 0x301c },
	{ .off = 0x3020 },
	{ .off = 0x3024 },
	{ .off = 0x3028 },
	{ .off = 0x302c },
	{ .off = 0x3030 },
	{ .off = 0x3034 },
	{ .off = 0x0300, .blk = G3D_BLK_CMU_PWR },
	{ .off = 0x0304, .blk = G3D_BLK_CMU_PWR },
	{ .off = 0x0308, .blk = G3D_BLK_CMU_PWR },
	{ .off = 0x0104, .blk = G3D_BLK_CMU_PWR },
};

static void g3d_update(void __iomem *base, u32 off, u32 mask, u32 val)
{
	u32 tmp = readl_relaxed(base + off);

	tmp = (tmp & ~mask) | (val & mask);
	writel_relaxed(tmp, base + off);
}

static int g3d_wait_status(u32 want)
{
	int i;

	for (i = 0; i < 20; i++) {
		if ((readl_relaxed(pmu + PMU_G3D_STATUS) & G3D_ON_MASK) == want)
			return 0;
		udelay(5);
	}

	for (i = 0; i < G3D_POLL_LOOPS; i++) {
		if ((readl_relaxed(pmu + PMU_G3D_STATUS) & G3D_ON_MASK) == want)
			return 0;
		usleep_range(G3D_POLL_US, G3D_POLL_US + 20);
	}

	return -ETIMEDOUT;
}

static void g3d_save_state(void)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(g3d_saved); i++) {
		struct g3d_reg *r = &g3d_saved[i];

		r->val = readl_relaxed(r->base + r->off);
	}
}

static void g3d_restore_state(void)
{
	unsigned int i;
	u32 busd_val = 0;
	bool has_busd = false;

	g3d_update(cmu_g3d, 0x1004, BIT(0), BIT(0));
	{
		int j;

		for (j = 0; j < 200; j++) {
			if (!(readl_relaxed(cmu_g3d + 0x1004) & BIT(16)))
				break;
			udelay(1);
		}
	}

	for (i = 0; i < ARRAY_SIZE(g3d_saved); i++) {
		if (g3d_saved[i].blk == G3D_BLK_CMU && g3d_saved[i].off == 0x1004) {
			busd_val = g3d_saved[i].val;
			has_busd = true;
			continue;
		}
		writel_relaxed(g3d_saved[i].val, g3d_saved[i].base + g3d_saved[i].off);
	}

	if (readl_relaxed(cmu_g3d + CMU_G3D_PLL_CON0) & BIT(31)) {
		int j;

		for (j = 0; j < 300; j++) {
			if (readl_relaxed(cmu_g3d + CMU_G3D_PLL_CON0) & BIT(29))
				break;
			udelay(1);
		}
		if (j == 300)
			pr_warn("exynos9610-g3d: PLL_G3D lock timeout on restore\n");
	}

	if (has_busd) {
		int j;

		writel_relaxed(busd_val, cmu_g3d + 0x1004);
		for (j = 0; j < 200; j++) {
			if (!(readl_relaxed(cmu_g3d + 0x1004) & BIT(16)))
				break;
			udelay(1);
		}
	}
}

static int g3d_power_off(void)
{
	long smc;

	g3d_save_state();

	smc = g3d_tz_smc(EXYNOS_PD_GET_IN_PD_DOWN);
	if (smc)
		pr_warn("exynos9610-g3d: TZPC save SMC returned %ld\n", smc);

	g3d_update(cmu_g3d, CMU_G3D_QCH_G3D, 0x7, G3D_OFF_QCH);
	g3d_update(pmu, PMU_CLKSTOP_OPEN, 0x3, 0x3);
	g3d_update(pmu, PMU_FORCE_AUTOCLKGATE, 0x1, 0x0);
	g3d_update(pmu, PMU_CLKSTOP, 0x1, 0x1);
	g3d_update(pmu, PMU_DISABLE_PLL, 0x1, 0x0);
	g3d_update(pmu, PMU_RESET_LOGIC, 0x3, 0x0);
	g3d_update(pmu, PMU_MEMORY, 0x3, 0x0);
	g3d_update(pmu, PMU_RESET_CMU, 0x3, 0x0);
	g3d_update(pmu, PMU_LPI_RESIDUAL, 0x1, 0x0);

	writel_relaxed(0, pmu + PMU_G3D_CONFIGURATION);

	return g3d_wait_status(0);
}

static int g3d_power_on(void)
{
	long smc;
	int ret;

	writel_relaxed(G3D_ON_MASK, pmu + PMU_G3D_CONFIGURATION);

	ret = g3d_wait_status(G3D_ON_MASK);
	if (ret)
		return ret;

	smc = g3d_tz_smc(EXYNOS_PD_WAKEUP_PD_DOWN);
	if (smc)
		pr_warn("exynos9610-g3d: TZPC restore SMC returned %ld\n", smc);

	g3d_restore_state();
	g3d_update(cmu_g3d, CMU_G3D_QCH_G3D, 0x7, G3D_ON_QCH);

	return 0;
}

struct g3d_pd {
	struct generic_pm_domain genpd;
};

static int g3d_pd_power_on(struct generic_pm_domain *genpd)
{
	int ret;

	mutex_lock(&g3d_lock);
	ret = g3d_power_on();
	if (!ret)
		g3d_is_off = false;
	mutex_unlock(&g3d_lock);

	return ret;
}

static int g3d_pd_power_off(struct generic_pm_domain *genpd)
{
	int ret;

	if (!allow_power_off)
		return -EBUSY;

	mutex_lock(&g3d_lock);
	ret = g3d_power_off();
	if (!ret)
		g3d_is_off = true;
	mutex_unlock(&g3d_lock);

	return ret;
}

static int g3d_dump_show(struct seq_file *s, void *unused)
{
	static const struct {
		const char *name;
		u32 off;
	} pmu_regs[] = {
		{ "G3D_CONFIGURATION", PMU_G3D_CONFIGURATION },
		{ "G3D_STATUS", PMU_G3D_STATUS },
		{ "CLKSTOP_OPEN", PMU_CLKSTOP_OPEN },
		{ "FORCE_AUTOCLKGATE", PMU_FORCE_AUTOCLKGATE },
		{ "CLKSTOP", PMU_CLKSTOP },
		{ "DISABLE_PLL", PMU_DISABLE_PLL },
		{ "RESET_LOGIC", PMU_RESET_LOGIC },
		{ "MEMORY", PMU_MEMORY },
		{ "RESET_CMU", PMU_RESET_CMU },
		{ "LPI_RESIDUAL", PMU_LPI_RESIDUAL },
	};
	unsigned int i;

	mutex_lock(&g3d_lock);

	seq_printf(s, "domain: %s\n", g3d_is_off ? "off" : "on");
	for (i = 0; i < ARRAY_SIZE(pmu_regs); i++)
		seq_printf(s, "pmu  %-18s 0x%04x = 0x%08x\n", pmu_regs[i].name,
			   pmu_regs[i].off, readl_relaxed(pmu + pmu_regs[i].off));

	if (!g3d_is_off) {
		u32 pll = readl_relaxed(cmu_g3d + CMU_G3D_PLL_CON0);

		seq_printf(s, "cmu  PLL_CON0           0x0120 = 0x%08x (lock=%u enable=%u)\n",
			   pll, (pll >> 29) & 1, (pll >> 31) & 1);
		seq_printf(s, "cmu  QCH_CON_G3D_QCH    0x301c = 0x%08x\n",
			   readl_relaxed(cmu_g3d + CMU_G3D_QCH_G3D));
	} else {
		seq_puts(s, "cmu  (not readable while the domain is off)\n");
	}

	mutex_unlock(&g3d_lock);

	return 0;
}
DEFINE_SHOW_ATTRIBUTE(g3d_dump);

static ssize_t g3d_off_write(struct file *f, const char __user *buf,
			     size_t len, loff_t *ppos)
{
	char cmd[8];
	int ret = 0;

	if (len >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, buf, len))
		return -EFAULT;
	cmd[len] = '\0';

	if (!allow_power_off) {
		pr_err("exynos9610-g3d: refusing to power off; load with allow_power_off=1\n");
		return -EPERM;
	}

	mutex_lock(&g3d_lock);
	if (!g3d_is_off) {
		ret = g3d_power_off();
		if (ret) {
			pr_err("exynos9610-g3d: power off failed (%d)\n", ret);
		} else {
			g3d_is_off = true;
			pr_info("exynos9610-g3d: domain powered off\n");
		}
	}
	mutex_unlock(&g3d_lock);

	return ret ? ret : len;
}

static ssize_t g3d_on_write(struct file *f, const char __user *buf,
			    size_t len, loff_t *ppos)
{
	char cmd[8];
	int ret = 0;

	if (len >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, buf, len))
		return -EFAULT;
	cmd[len] = '\0';

	mutex_lock(&g3d_lock);
	if (g3d_is_off) {
		ret = g3d_power_on();
		if (ret) {
			pr_err("exynos9610-g3d: power on failed (%d)\n", ret);
		} else {
			g3d_is_off = false;
			pr_info("exynos9610-g3d: domain powered on\n");
		}
	}
	mutex_unlock(&g3d_lock);

	return ret ? ret : len;
}

static const struct file_operations g3d_off_fops = {
	.owner = THIS_MODULE,
	.write = g3d_off_write,
	.llseek = noop_llseek,
};

static const struct file_operations g3d_on_fops = {
	.owner = THIS_MODULE,
	.write = g3d_on_write,
	.llseek = noop_llseek,
};

static ssize_t g3d_tz_write(struct file *f, const char __user *buf,
			    size_t len, loff_t *ppos)
{
	long save, restore;

	mutex_lock(&g3d_lock);
	save = g3d_tz_smc(EXYNOS_PD_GET_IN_PD_DOWN);
	restore = g3d_tz_smc(EXYNOS_PD_WAKEUP_PD_DOWN);
	mutex_unlock(&g3d_lock);

	pr_info("exynos9610-g3d: TZPC smc save=%ld restore=%ld\n", save, restore);

	return len;
}

static const struct file_operations g3d_tz_fops = {
	.owner = THIS_MODULE,
	.write = g3d_tz_write,
	.llseek = noop_llseek,
};

static void __iomem *g3d_ioremap(struct platform_device *pdev, const char *name)
{
	struct resource *res;
	void __iomem *base;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, name);
	if (!res)
		return ERR_PTR(-ENODEV);

	base = devm_ioremap(&pdev->dev, res->start, resource_size(res));
	if (!base)
		return ERR_PTR(-ENOMEM);

	return base;
}

static int g3d_pd_probe(struct platform_device *pdev)
{
	struct g3d_pd *pd;
	unsigned int i;
	int ret;

	pmu = g3d_ioremap(pdev, "pmu");
	if (IS_ERR(pmu))
		return PTR_ERR(pmu);

	cmu_g3d = g3d_ioremap(pdev, "cmu-g3d");
	if (IS_ERR(cmu_g3d))
		return PTR_ERR(cmu_g3d);

	cmu_pwr = g3d_ioremap(pdev, "cmu-pwr");
	if (IS_ERR(cmu_pwr))
		return PTR_ERR(cmu_pwr);

	for (i = 0; i < ARRAY_SIZE(g3d_saved); i++)
		g3d_saved[i].base = g3d_saved[i].blk == G3D_BLK_CMU_PWR ?
				    cmu_pwr : cmu_g3d;

	pd = devm_kzalloc(&pdev->dev, sizeof(*pd), GFP_KERNEL);
	if (!pd)
		return -ENOMEM;

	pd->genpd.name = "pd-g3d";
	pd->genpd.power_on = g3d_pd_power_on;
	pd->genpd.power_off = g3d_pd_power_off;

	ret = pm_genpd_init(&pd->genpd, NULL, false);
	if (ret)
		return ret;

	ret = of_genpd_add_provider_simple(pdev->dev.of_node, &pd->genpd);
	if (ret) {
		pm_genpd_remove(&pd->genpd);
		return ret;
	}

	platform_set_drvdata(pdev, pd);

	g3d_debugfs = debugfs_create_dir("exynos9610-g3d", NULL);
	debugfs_create_file("dump", 0400, g3d_debugfs, NULL, &g3d_dump_fops);
	debugfs_create_file("off", 0200, g3d_debugfs, NULL, &g3d_off_fops);
	debugfs_create_file("on", 0200, g3d_debugfs, NULL, &g3d_on_fops);
	debugfs_create_file("tz-probe", 0200, g3d_debugfs, NULL, &g3d_tz_fops);

	dev_info(&pdev->dev, "G3D power domain registered\n");

	return 0;
}

static void g3d_pd_remove(struct platform_device *pdev)
{
	struct g3d_pd *pd = platform_get_drvdata(pdev);

	debugfs_remove_recursive(g3d_debugfs);
	of_genpd_del_provider(pdev->dev.of_node);
	pm_genpd_remove(&pd->genpd);
}

static const struct of_device_id g3d_pd_of_match[] = {
	{ .compatible = "samsung,exynos9610-g3d-pd" },
	{ }
};
MODULE_DEVICE_TABLE(of, g3d_pd_of_match);

static struct platform_driver g3d_pd_driver = {
	.probe = g3d_pd_probe,
	.remove = g3d_pd_remove,
	.driver = {
		.name = "exynos9610-g3d-pd",
		.of_match_table = g3d_pd_of_match,
	},
};
module_platform_driver(g3d_pd_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Exynos 9610 G3D power-domain driver");
