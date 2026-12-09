// SPDX-License-Identifier: GPL-2.0
/*
 * Exynos 9610/9611 system suspend-to-RAM (SYS_SLEEP / deep) driver.
 *
 * Uses the vendor 4.14 PMUCAL SYS_SLEEP register sequences and PSCI v0.1
 * cpu_suspend(0x03000000, __pa_symbol(cpu_resume)) entry.
 *
 * Opt-in by default: write 1 to /sys/module/exynos9610_pm/parameters/enable_deep
 * to register suspend_set_ops() and expose [deep] in /sys/power/mem_sleep.
 */

#include <linux/cpu_pm.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/psci.h>
#include <linux/suspend.h>
#include <linux/syscore_ops.h>

#include <asm/suspend.h>

#include "exynos9610-pm-seq.h"

#define EXYNOS9610_PMU_BASE		0x11860000U
#define EXYNOS9610_PMU_CONN_REQ		0x00c0U
#define EXYNOS9610_PMU_WAKEUP_STAT	0x0600U
#define EXYNOS9610_PMU_WAKEUP_STAT2	0x060cU
#define EXYNOS9610_PMU_WAKEUP_MASK	0x0610U
#define EXYNOS9610_PMU_WAKEUP_MASK2	0x0614U
#define EXYNOS9610_PMU_WAKEUP_MASK3	0x0618U
#define EXYNOS9610_PMU_WAKEUP_MASK4	0x061cU
#define EXYNOS9610_PSCI_SYS_SICD	0x00000001U
#define EXYNOS9610_PSCI_SYS_SLEEP	0x03000000U
#define EXYNOS9610_MAP_SIZE		0x10000U
#define EXYNOS9610_MAX_MAPS		40

struct exynos9610_pm_map {
	u32 base_pa;
	void __iomem *base_va;
};

static struct exynos9610_pm_map pm_maps[EXYNOS9610_MAX_MAPS];
static unsigned int pm_nr_maps;
static void __iomem *pmu_base;
static bool early_wakeup;
static bool deep_registered;
static bool enable_deep;
static unsigned long sleep_count;
static unsigned long early_wakeup_count;

static void __iomem *exynos9610_pm_get_va(u32 base_pa)
{
	unsigned int i;

	for (i = 0; i < pm_nr_maps; i++) {
		if (pm_maps[i].base_pa == base_pa)
			return pm_maps[i].base_va;
	}

	return NULL;
}

static int exynos9610_pm_map_one(u32 base_pa)
{
	void __iomem *va;

	if (!base_pa || exynos9610_pm_get_va(base_pa))
		return 0;

	if (pm_nr_maps >= EXYNOS9610_MAX_MAPS)
		return -ENOSPC;

	va = ioremap(base_pa, EXYNOS9610_MAP_SIZE);
	if (!va) {
		pr_err("exynos9610-pm: failed to map 0x%08x\n", base_pa);
		return -ENOMEM;
	}

	pm_maps[pm_nr_maps].base_pa = base_pa;
	pm_maps[pm_nr_maps].base_va = va;
	pm_nr_maps++;
	return 0;
}

static int exynos9610_pm_map_seq(struct exynos9610_pm_seq *seq, size_t n)
{
	size_t i;
	int ret;

	for (i = 0; i < n; i++) {
		ret = exynos9610_pm_map_one(seq[i].base_pa);
		if (ret)
			return ret;
		ret = exynos9610_pm_map_one(seq[i].cond_base_pa);
		if (ret)
			return ret;
	}
	return 0;
}

static bool exynos9610_pm_check_cond(const struct exynos9610_pm_seq *s)
{
	void __iomem *va;
	u32 reg;

	if (!s->cond_base_pa)
		return true;

	va = exynos9610_pm_get_va(s->cond_base_pa);
	if (!va)
		return false;

	reg = readl(va + s->cond_offset) & s->cond_mask;
	return reg == s->cond_value;
}

static bool exynos9610_pm_check_value(const struct exynos9610_pm_seq *s)
{
	void __iomem *va = exynos9610_pm_get_va(s->base_pa);

	if (!va)
		return false;

	return (readl(va + s->offset) & s->mask) == s->value;
}

static void exynos9610_pm_write(const struct exynos9610_pm_seq *s)
{
	void __iomem *va = exynos9610_pm_get_va(s->base_pa);
	u32 reg;

	if (!va)
		return;

	if (s->mask == U32_MAX) {
		writel(s->value, va + s->offset);
	} else {
		reg = readl(va + s->offset);
		reg = (reg & ~s->mask) | (s->value & s->mask);
		writel(reg, va + s->offset);
	}
}

static void exynos9610_pm_save_seq(struct exynos9610_pm_seq *seq, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		struct exynos9610_pm_seq *s = &seq[i];
		void __iomem *va;

		s->need_restore = false;
		switch (s->op) {
		case PMUCAL_COND_SAVE_RESTORE:
			if (!exynos9610_pm_check_cond(s))
				break;
			fallthrough;
		case PMUCAL_SAVE_RESTORE:
			va = exynos9610_pm_get_va(s->base_pa);
			if (va) {
				s->value = readl(va + s->offset) & s->mask;
				s->need_restore = true;
			}
			break;
		case PMUCAL_READ:
			va = exynos9610_pm_get_va(s->base_pa);
			if (va)
				s->value = readl(va + s->offset) & s->mask;
			break;
		default:
			break;
		}
	}
}

static int exynos9610_pm_wait(const struct exynos9610_pm_seq *s)
{
	void __iomem *va = exynos9610_pm_get_va(s->base_pa);
	int tries;

	if (!va)
		return -ENODEV;

	for (tries = 0; tries < 1000; tries++) {
		if ((readl(va + s->offset) & s->mask) == s->value)
			return 0;
		udelay(1);
	}

	pr_warn("exynos9610-pm: timeout waiting for %s (0x%08x+0x%x)\n",
		s->name, s->base_pa, s->offset);
	return -ETIMEDOUT;
}

static void exynos9610_pm_run_seq(struct exynos9610_pm_seq *seq, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		struct exynos9610_pm_seq *s = &seq[i];

		if (s->need_skip) {
			s->need_skip = false;
			continue;
		}

		switch (s->op) {
		case PMUCAL_COND_SAVE_RESTORE:
			if (!exynos9610_pm_check_cond(s))
				break;
			fallthrough;
		case PMUCAL_SAVE_RESTORE:
			if (s->need_restore) {
				s->need_restore = false;
				exynos9610_pm_write(s);
			}
			break;
		case PMUCAL_CHECK_SKIP:
			if (i + 1 < n)
				seq[i + 1].need_skip = exynos9610_pm_check_value(s);
			break;
		case PMUCAL_COND_CHECK_SKIP:
			if (i + 1 < n) {
				if (exynos9610_pm_check_cond(s))
					seq[i + 1].need_skip =
						exynos9610_pm_check_value(s);
				else
					seq[i + 1].need_skip = true;
			}
			break;
		case PMUCAL_WAIT:
			exynos9610_pm_wait(s);
			break;
		case PMUCAL_WRITE:
			exynos9610_pm_write(s);
			break;
		default:
			break;
		}
	}
}

static int exynos9610_pm_syscore_suspend(void)
{
	early_wakeup = false;
	if (pmu_base) {
		writel(0xd0097e7eU, pmu_base + EXYNOS9610_PMU_WAKEUP_MASK);
		writel(0xffff00ffU, pmu_base + EXYNOS9610_PMU_WAKEUP_MASK2);
		writel(0xffff00ffU, pmu_base + EXYNOS9610_PMU_WAKEUP_MASK3);
		writel(0x00000000U, pmu_base + EXYNOS9610_PMU_WAKEUP_MASK4);
	}
	exynos9610_pm_save_seq(save_sleep, ARRAY_SIZE(save_sleep));
	exynos9610_pm_run_seq(enter_sleep, ARRAY_SIZE(enter_sleep));
	return 0;
}

static void exynos9610_pm_syscore_resume(void)
{
	if (early_wakeup) {
		exynos9610_pm_run_seq(earlywkup_sleep,
				      ARRAY_SIZE(earlywkup_sleep));
		exynos9610_pm_run_seq(save_sleep, ARRAY_SIZE(save_sleep));
		early_wakeup_count++;
	} else {
		exynos9610_pm_run_seq(exit_sleep, ARRAY_SIZE(exit_sleep));
		exynos9610_pm_run_seq(save_sleep, ARRAY_SIZE(save_sleep));
		sleep_count++;
	}
}

static struct syscore_ops exynos9610_pm_syscore_ops = {
	.suspend = exynos9610_pm_syscore_suspend,
	.resume  = exynos9610_pm_syscore_resume,
};

static int exynos9610_pm_finisher(unsigned long arg)
{
	phys_addr_t pa_cpu_resume = __pa_symbol_nodebug((unsigned long)cpu_resume);

	return psci_ops.cpu_suspend((u32)arg, pa_cpu_resume);
}

static int exynos9610_pm_enter(suspend_state_t state)
{
	int ret;

	if (state != PM_SUSPEND_MEM)
		return -EINVAL;

	if (!psci_ops.cpu_suspend)
		return -EOPNOTSUPP;

	ret = cpu_pm_enter();
	if (ret)
		return ret;

	ret = cpu_suspend(EXYNOS9610_PSCI_SYS_SLEEP, exynos9610_pm_finisher);

	cpu_pm_exit();

	early_wakeup = !!ret;
	return ret;
}

static const struct platform_suspend_ops exynos9610_pm_ops = {
	.enter = exynos9610_pm_enter,
	.valid = suspend_valid_only_mem,
};

static int exynos9610_pm_set_enable_deep(const char *val,
					 const struct kernel_param *kp)
{
	bool want;
	int ret;

	ret = kstrtobool(val, &want);
	if (ret)
		return ret;

	if (want && !deep_registered) {
		if (!pmu_base || !psci_ops.cpu_suspend)
			return -ENODEV;
		register_syscore_ops(&exynos9610_pm_syscore_ops);
		suspend_set_ops(&exynos9610_pm_ops);
		deep_registered = true;
		pr_info("exynos9610-pm: registered [deep] SYS_SLEEP suspend ops\n");
	} else if (!want && deep_registered) {
		suspend_set_ops(NULL);
		unregister_syscore_ops(&exynos9610_pm_syscore_ops);
		deep_registered = false;
		pr_info("exynos9610-pm: unregistered [deep] suspend ops\n");
	}

	enable_deep = want;
	return 0;
}

static const struct kernel_param_ops enable_deep_ops = {
	.set = exynos9610_pm_set_enable_deep,
	.get = param_get_bool,
};

module_param_cb(enable_deep, &enable_deep_ops, &enable_deep, 0644);
MODULE_PARM_DESC(enable_deep, "Enable [deep] (SYS_SLEEP) suspend ops (default N)");
module_param(sleep_count, ulong, 0444);
module_param(early_wakeup_count, ulong, 0444);

static int __init exynos9610_pm_init(void)
{
	struct device_node *np;
	int ret;

	np = of_find_compatible_node(NULL, NULL, "samsung,exynos9610-pmu");
	if (!np)
		return -ENODEV;
	of_node_put(np);

	ret = exynos9610_pm_map_seq(enter_sicd, ARRAY_SIZE(enter_sicd));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(exit_sicd, ARRAY_SIZE(exit_sicd));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(earlywkup_sicd, ARRAY_SIZE(earlywkup_sicd));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(enter_sleep, ARRAY_SIZE(enter_sleep));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(save_sleep, ARRAY_SIZE(save_sleep));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(exit_sleep, ARRAY_SIZE(exit_sleep));
	if (ret)
		return ret;
	ret = exynos9610_pm_map_seq(earlywkup_sleep, ARRAY_SIZE(earlywkup_sleep));
	if (ret)
		return ret;

	pmu_base = exynos9610_pm_get_va(EXYNOS9610_PMU_BASE);
	if (!pmu_base)
		return -ENODEV;

	if (enable_deep && psci_ops.cpu_suspend) {
		register_syscore_ops(&exynos9610_pm_syscore_ops);
		suspend_set_ops(&exynos9610_pm_ops);
		deep_registered = true;
	}

	pr_info("exynos9610-pm: initialized (%u regions mapped, enable_deep=%d)\n",
		pm_nr_maps, deep_registered);
	return 0;
}
late_initcall(exynos9610_pm_init);

MODULE_DESCRIPTION("Exynos 9610/9611 SYS_SLEEP (deep) suspend driver");
MODULE_LICENSE("GPL");
