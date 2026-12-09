// SPDX-License-Identifier: GPL-2.0

#include <linux/bitops.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/thermal.h>
#include <linux/units.h>

#define EXYNOS9610_TMU_REG_TRIMINFO0		0x00
#define EXYNOS9610_TMU_REG_CONTROL		0x20
#define EXYNOS9610_TMU_CORE_EN			BIT(0)
#define EXYNOS9610_TMU_REG_CURRENT_TEMP0	0x40
#define EXYNOS9610_TMU_REG_CURRENT_TEMP2	0x70

#define EXYNOS9610_TMU_TEMP_MASK		GENMASK(8, 0)

#define EXYNOS9610_TMU_FIRST_POINT_TRIM		25

#define EXYNOS9610_TMU_CODE_PER_DEGREE		2

struct exynos9610_tmu_point {
	u16 reg;
	u8 shift;
};

static const struct exynos9610_tmu_point exynos9610_tmu_points[] = {
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP0, 0 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP0, 9 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP0 + 4, 0 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP0 + 4, 9 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP2, 0 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP2, 9 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP2 + 4, 0 },
	{ EXYNOS9610_TMU_REG_CURRENT_TEMP2 + 4, 9 },
};

#define EXYNOS9610_TMU_SENSOR_MAX	ARRAY_SIZE(exynos9610_tmu_points)

struct exynos9610_tmu {
	void __iomem *base;
	struct clk *clk;
	u32 trim[ARRAY_SIZE(exynos9610_tmu_points)];
};

#define EXYNOS9610_TMU_HISTORY	3

#define EXYNOS9610_TMU_MAX_STEP		(15 * MILLIDEGREE_PER_DEGREE)

struct exynos9610_tmu_zone {
	struct exynos9610_tmu *tmu;
	unsigned int sensor;
	int hist[EXYNOS9610_TMU_HISTORY];
	int last;
	unsigned int n;
};

static int exynos9610_tmu_code_to_temp(struct exynos9610_tmu *tmu,
				       unsigned int sensor, unsigned int code)
{
	int delta = code - (tmu->trim[sensor] & EXYNOS9610_TMU_TEMP_MASK);

	return DIV_ROUND_CLOSEST(delta * MILLIDEGREE_PER_DEGREE,
				 EXYNOS9610_TMU_CODE_PER_DEGREE) +
	       EXYNOS9610_TMU_FIRST_POINT_TRIM * MILLIDEGREE_PER_DEGREE;
}

static int exynos9610_tmu_get_temp(struct thermal_zone_device *tz, int *temp)
{
	struct exynos9610_tmu_zone *zone = thermal_zone_device_priv(tz);
	struct exynos9610_tmu *tmu = zone->tmu;
	unsigned int i, first, last;
	int hottest = INT_MIN;
	int a, b, c;

	if (zone->sensor < EXYNOS9610_TMU_SENSOR_MAX) {
		first = zone->sensor;
		last = zone->sensor + 1;
	} else {
		first = 0;
		last = EXYNOS9610_TMU_SENSOR_MAX;
	}

	for (i = first; i < last; i++) {
		const struct exynos9610_tmu_point *p = &exynos9610_tmu_points[i];
		unsigned int code;
		int temp;

		if (!(tmu->trim[i] & EXYNOS9610_TMU_TEMP_MASK))
			continue;

		code = (readl(tmu->base + p->reg) >> p->shift) &
		       EXYNOS9610_TMU_TEMP_MASK;
		if (!code)
			continue;

		temp = exynos9610_tmu_code_to_temp(tmu, i, code);
		if (temp < -40000 || temp > 150000)
			continue;

		hottest = max(hottest, temp);
	}

	if (hottest == INT_MIN)
		return -ENODATA;

	zone->hist[zone->n % EXYNOS9610_TMU_HISTORY] = hottest;
	zone->n++;

	if (zone->n == 1) {
		zone->last = hottest;
		*temp = hottest;
		return 0;
	}

	if (zone->n < EXYNOS9610_TMU_HISTORY) {
		*temp = clamp(hottest, zone->last - EXYNOS9610_TMU_MAX_STEP,
			      zone->last + EXYNOS9610_TMU_MAX_STEP);
		zone->last = *temp;
		return 0;
	}

	a = zone->hist[0];
	b = zone->hist[1];
	c = zone->hist[2];
	*temp = clamp(max(min(a, b), min(max(a, b), c)),
		      zone->last - EXYNOS9610_TMU_MAX_STEP,
		      zone->last + EXYNOS9610_TMU_MAX_STEP);
	zone->last = *temp;

	return 0;
}

static int exynos9610_tmu_raw_show(struct seq_file *s, void *unused)
{
	struct exynos9610_tmu *tmu = s->private;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(tmu->trim); i++)
		seq_printf(s, "trim%u %08x\n", i, tmu->trim[i]);

	for (i = 0x00; i <= 0x1c; i += 4)
		seq_printf(s, "%02x %08x\n", i, readl(tmu->base + i));
	for (i = 0x20; i <= 0x74; i += 4)
		seq_printf(s, "%02x %08x\n", i, readl(tmu->base + i));
	for (i = 0x440; i <= 0x448; i += 4)
		seq_printf(s, "%03x %08x\n", i, readl(tmu->base + i));

	return 0;
}
DEFINE_SHOW_ATTRIBUTE(exynos9610_tmu_raw);

static const struct thermal_zone_device_ops exynos9610_tmu_ops = {
	.get_temp = exynos9610_tmu_get_temp,
};

static int exynos9610_tmu_probe(struct platform_device *pdev)
{
	struct exynos9610_tmu *tmu;
	struct thermal_zone_device *tz;
	struct device *dev = &pdev->dev;
	unsigned int i, zones;
	u32 ctrl;

	tmu = devm_kzalloc(dev, sizeof(*tmu), GFP_KERNEL);
	if (!tmu)
		return -ENOMEM;

	tmu->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(tmu->base))
		return PTR_ERR(tmu->base);

	tmu->clk = devm_clk_get_enabled(dev, "tmu");
	if (IS_ERR(tmu->clk))
		return dev_err_probe(dev, PTR_ERR(tmu->clk),
				     "failed to enable TMU clock\n");

	for (i = 0; i < ARRAY_SIZE(tmu->trim); i++)
		tmu->trim[i] = readl(tmu->base +
				     EXYNOS9610_TMU_REG_TRIMINFO0 + i * 4);

	ctrl = readl(tmu->base + EXYNOS9610_TMU_REG_CONTROL);
	ctrl |= EXYNOS9610_TMU_CORE_EN;
	writel(ctrl, tmu->base + EXYNOS9610_TMU_REG_CONTROL);

	platform_set_drvdata(pdev, tmu);

	zones = 0;
	for (i = 0; i <= EXYNOS9610_TMU_SENSOR_MAX; i++) {
		struct exynos9610_tmu_zone *zone;

		zone = devm_kzalloc(dev, sizeof(*zone), GFP_KERNEL);
		if (!zone)
			return -ENOMEM;
		zone->tmu = tmu;
		zone->sensor = i;

		tz = devm_thermal_of_zone_register(dev, i, zone,
						   &exynos9610_tmu_ops);
		if (IS_ERR(tz)) {
			if (PTR_ERR(tz) == -ENODEV)
				continue;
			return dev_err_probe(dev, PTR_ERR(tz),
					     "failed to register zone %u\n", i);
		}
		zones++;
	}

	if (!zones)
		return dev_err_probe(dev, -ENODEV,
				     "no thermal zones reference this sensor\n");

	debugfs_create_file("raw", 0444, NULL, tmu, &exynos9610_tmu_raw_fops);

	dev_info(dev, "%u thermal zone(s), trim %08x %08x %08x\n", zones,
		 tmu->trim[0], tmu->trim[2], tmu->trim[4]);

	return 0;
}

static const struct of_device_id exynos9610_tmu_match[] = {
	{ .compatible = "samsung,exynos9610-tmu" },
	{ }
};
MODULE_DEVICE_TABLE(of, exynos9610_tmu_match);

static struct platform_driver exynos9610_tmu_driver = {
	.probe = exynos9610_tmu_probe,
	.driver = {
		.name = "exynos9610-tmu",
		.of_match_table = exynos9610_tmu_match,
	},
};
module_platform_driver(exynos9610_tmu_driver);

MODULE_DESCRIPTION("Samsung Exynos 9610/9611 TMU driver");
MODULE_LICENSE("GPL");
