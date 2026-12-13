// SPDX-License-Identifier: GPL-2.0
//
// Exynos Generic power domain support.
//
// Copyright (c) 2012 Samsung Electronics Co., Ltd.
//		http://www.samsung.com
//
// Implementation of Exynos specific power domain control which is used in
// conjunction with runtime-pm. Support for both device-tree and non-device-tree
// based power domain support is included.

#include <linux/arm-smccc.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/pm_domain.h>
#include <linux/delay.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/pm_runtime.h>

#include "exynos9610-pd-seq.h"

struct exynos_pm_domain_config {
	/* Value for LOCAL_PWR_CFG and STATUS fields for each domain */
	u32 local_pwr_cfg;
};

/*
 * Exynos specific wrapper around the generic power domain
 */
struct exynos_pm_domain {
	void __iomem *base;
	void __iomem *cmu_base;
	void __iomem *sysreg_base;
	const struct exynos9610_pd_desc *desc;
	u32 *saved_vals;
	bool saved_valid;
	struct generic_pm_domain pd;
	u32 local_pwr_cfg;
	u32 tzpc_addr;
};

#define EXYNOS_SMC_PREPARE_PD_ONOFF	0x82000410

static void exynos9610_pd_save(struct exynos_pm_domain *pd)
{
	size_t i;

	if (!pd->desc || !pd->saved_vals)
		return;

	for (i = 0; i < pd->desc->num_regs; i++) {
		const struct exynos9610_pd_reg *r = &pd->desc->regs[i];
		void __iomem *base = (r->base_pa == pd->desc->cmu_pa)
				     ? pd->cmu_base : pd->sysreg_base;

		pd->saved_vals[i] = readl_relaxed(base + r->offset) & r->mask;
	}
	pd->saved_valid = true;
}

static void exynos9610_pd_restore(struct exynos_pm_domain *pd)
{
	size_t i;

	if (!pd->desc || !pd->saved_vals || !pd->saved_valid)
		return;

	for (i = 0; i < pd->desc->num_regs; i++) {
		const struct exynos9610_pd_reg *r = &pd->desc->regs[i];
		void __iomem *base = (r->base_pa == pd->desc->cmu_pa)
				     ? pd->cmu_base : pd->sysreg_base;

		if (r->mask == U32_MAX) {
			writel_relaxed(pd->saved_vals[i], base + r->offset);
		} else {
			u32 val = readl_relaxed(base + r->offset);

			val = (val & ~r->mask) | pd->saved_vals[i];
			writel_relaxed(val, base + r->offset);
		}
	}
	pd->saved_valid = false;
}

static int exynos_pd_power(struct generic_pm_domain *domain, bool power_on)
{
	struct exynos_pm_domain *pd;
	struct arm_smccc_res res;
	void __iomem *base;
	u32 timeout, pwr;
	char *op;

	pd = container_of(domain, struct exynos_pm_domain, pd);
	base = pd->base;

	if (!power_on) {
		exynos9610_pd_save(pd);
		wmb();
		if (pd->tzpc_addr)
			arm_smccc_smc(EXYNOS_SMC_PREPARE_PD_ONOFF, 0,
				      pd->tzpc_addr, 0, 0, 0, 0, 0, &res);
	}

	pwr = power_on ? pd->local_pwr_cfg : 0;
	writel_relaxed(pwr, base);
	wmb();

	timeout = 20;

	while ((readl_relaxed(base + 0x4) & pd->local_pwr_cfg) != pwr) {
		if (!timeout) {
			op = (power_on) ? "enable" : "disable";
			pr_err("Power domain %s %s failed (status=0x%x opt=0x%x)\n",
			       domain->name, op,
			       readl_relaxed(base + 0x4),
			       readl_relaxed(base + 0x8));
			if (!power_on) {
				u32 rb_timeout = 20;

				writel_relaxed(pd->local_pwr_cfg, base);
				wmb();
				while ((readl_relaxed(base + 0x4) & pd->local_pwr_cfg) !=
				       pd->local_pwr_cfg && rb_timeout--) {
					cpu_relax();
					usleep_range(80, 100);
				}
				if (pd->tzpc_addr)
					arm_smccc_smc(EXYNOS_SMC_PREPARE_PD_ONOFF, 1,
						      pd->tzpc_addr, 0, 0, 0, 0, 0, &res);
				exynos9610_pd_restore(pd);
				wmb();
			}
			return -ETIMEDOUT;
		}
		timeout--;
		cpu_relax();
		usleep_range(80, 100);
	}

	if (power_on) {
		if (pd->tzpc_addr) {
			arm_smccc_smc(EXYNOS_SMC_PREPARE_PD_ONOFF, 1,
				      pd->tzpc_addr, 0, 0, 0, 0, 0, &res);
			pr_info("exynos_pd_power: %s on tzpc=0x%x smc_ret=%ld status=0x%x\n",
				domain->name, pd->tzpc_addr, res.a0,
				readl_relaxed(base + 0x4));
		}
		exynos9610_pd_restore(pd);
		wmb();
	}

	return 0;
}

static int exynos_pd_power_on(struct generic_pm_domain *domain)
{
	return exynos_pd_power(domain, true);
}

static int exynos_pd_power_off(struct generic_pm_domain *domain)
{
	return exynos_pd_power(domain, false);
}

static const struct exynos_pm_domain_config exynos4210_cfg = {
	.local_pwr_cfg		= 0x7,
};

static const struct exynos_pm_domain_config exynos5433_cfg = {
	.local_pwr_cfg		= 0xf,
};

static const struct of_device_id exynos_pm_domain_of_match[] = {
	{
		.compatible = "samsung,exynos4210-pd",
		.data = &exynos4210_cfg,
	}, {
		.compatible = "samsung,exynos5433-pd",
		.data = &exynos5433_cfg,
	},
	{ },
};

static const char *exynos_get_domain_name(struct device *dev,
					  struct device_node *node)
{
	const char *name;

	if (of_property_read_string(node, "label", &name) < 0)
		name = kbasename(node->full_name);
	return devm_kstrdup_const(dev, name, GFP_KERNEL);
}

static int exynos_pd_probe(struct platform_device *pdev)
{
	const struct exynos_pm_domain_config *pm_domain_cfg;
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct of_phandle_args child, parent;
	struct exynos_pm_domain *pd;
	int on, ret;

	pm_domain_cfg = of_device_get_match_data(dev);
	pd = devm_kzalloc(dev, sizeof(*pd), GFP_KERNEL);
	if (!pd)
		return -ENOMEM;

	pd->pd.name = exynos_get_domain_name(dev, np);
	if (!pd->pd.name)
		return -ENOMEM;

	pd->base = of_iomap(np, 0);
	if (!pd->base)
		return -ENODEV;

	pd->pd.power_off = exynos_pd_power_off;
	pd->pd.power_on = exynos_pd_power_on;
	pd->local_pwr_cfg = pm_domain_cfg->local_pwr_cfg;
	of_property_read_u32(np, "samsung,tzpc-addr", &pd->tzpc_addr);

	{
		struct resource r;
		size_t i;

		if (of_address_to_resource(np, 0, &r) == 0) {
			for (i = 0; i < ARRAY_SIZE(exynos9610_pd_descs); i++) {
				const struct exynos9610_pd_desc *d = &exynos9610_pd_descs[i];

				if (r.start != d->pmu_pa)
					continue;
				pd->cmu_base = devm_ioremap(dev, d->cmu_pa, 0x4000);
				pd->sysreg_base = devm_ioremap(dev, d->sysreg_pa, 0x2000);
				pd->saved_vals = devm_kcalloc(dev, d->num_regs,
							      sizeof(u32), GFP_KERNEL);
				if (pd->cmu_base && pd->sysreg_base && pd->saved_vals) {
					void __iomem *mem_opt;
					u32 opt;

					pd->desc = d;
					opt = readl_relaxed(pd->base + 0x8);
					opt = (opt & ~0x3U) | 0x2U;
					writel_relaxed(opt, pd->base + 0x8);

					mem_opt = ioremap(d->pmu_pa + 0xa08, sizeof(u32));
					if (mem_opt) {
						opt = readl_relaxed(mem_opt);
						opt = (opt & ~0x3U) | 0x2U;
						writel_relaxed(opt, mem_opt);
						iounmap(mem_opt);
					}
					pr_info("exynos_pd_probe: %s wired 4.14 CMU save/restore (%zu regs)\n",
						d->name, d->num_regs);
				}
				break;
			}
		}
	}

	on = (readl_relaxed(pd->base + 0x4) & pd->local_pwr_cfg) == pd->local_pwr_cfg;
	if (on && pd->tzpc_addr) {
		struct arm_smccc_res res;

		arm_smccc_smc(EXYNOS_SMC_PREPARE_PD_ONOFF, 1, pd->tzpc_addr,
			      0, 0, 0, 0, 0, &res);
		pr_info("exynos_pd_probe: %s already on, tzpc=0x%x smc_ret=%ld\n",
			pd->pd.name, pd->tzpc_addr, res.a0);
	}

	if (of_property_read_bool(np, "samsung,always-on")) {
		pd->pd.flags |= GENPD_FLAG_ALWAYS_ON;
		if (!on && !exynos_pd_power_on(&pd->pd))
			on = pd->local_pwr_cfg;
	}

	pm_genpd_init(&pd->pd, NULL, !on);
	ret = of_genpd_add_provider_simple(np, &pd->pd);

	if (ret == 0 && of_parse_phandle_with_args(np, "power-domains",
				      "#power-domain-cells", 0, &parent) == 0) {
		child.np = np;
		child.args_count = 0;

		if (of_genpd_add_subdomain(&parent, &child))
			pr_warn("%pOF failed to add subdomain: %pOF\n",
				parent.np, child.np);
		else
			pr_info("%pOF has as child subdomain: %pOF.\n",
				parent.np, child.np);
	}

	pm_runtime_enable(dev);
	return ret;
}

static struct platform_driver exynos_pd_driver = {
	.probe	= exynos_pd_probe,
	.driver	= {
		.name		= "exynos-pd",
		.of_match_table	= exynos_pm_domain_of_match,
		.suppress_bind_attrs = true,
	}
};

static __init int exynos4_pm_init_power_domain(void)
{
	return platform_driver_register(&exynos_pd_driver);
}
core_initcall(exynos4_pm_init_power_domain);
