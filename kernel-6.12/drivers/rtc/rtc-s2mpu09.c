// SPDX-License-Identifier: GPL-2.0-only
/*
 * Samsung S2MPU09 PMIC RTC driver over the Exynos ACPM PMIC protocol.
 */

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/firmware/samsung/exynos-acpm-protocol.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/pm_wakeup.h>
#include <linux/rtc.h>
#include <linux/slab.h>

#define S2MPU09_PMIC_CHAN		2
#define S2MPU09_TOP_TYPE		0
#define S2MPU09_PMIC_TYPE		1
#define S2MPU09_RTC_TYPE		2

/* TOP registers (slave/type 0x00) */
#define S2MPU09_TOP_REG_INTSRC		0x01
#define S2MPU09_TOP_REG_INTSRC_MASK	0x02
#define S2MPU09_IRQSRC_PMIC		BIT(0)

/* PMIC registers (slave/type 0x01) */
#define S2MPU09_PMIC_REG_INT1		0x00
#define S2MPU09_PMIC_REG_INT1M		0x05
#define S2MPU09_PMIC_REG_INT2M		0x06
#define S2MPU09_PMIC_REG_STATUS2	0x0b
#define S2MPU09_PMIC_NR_INT_REGS	5
#define S2MPU09_PMIC_INT2_IDX		1
#define S2MPU09_PMIC_RTCA0_MASK		BIT(2)

/* RTC registers (slave/type 0x02) */
#define S2MP_RTC_REG_CTRL		0x00
#define S2MP_RTC_REG_UPDATE		0x02
#define S2MP_RTC_REG_CAPSEL		0x03
#define S2MP_RTC_REG_SEC		0x05
#define S2MP_RTC_REG_A0SEC		0x0c

/* RTC_CTRL */
#define MODEL24_MASK			BIT(1)

/* RTC_UPDATE */
#define RTC_RUDR_MASK			BIT(0)
#define RTC_WUDR_MASK_REV		BIT(1)
#define RTC_FREEZE_MASK			BIT(2)
#define RTC_AUDR_MASK_REV		BIT(4)

/* RTC_HOUR / ALARM */
#define HOUR_PM_MASK			BIT(6)
#define ALARM_ENABLE_MASK		BIT(7)

enum {
	RTC_SEC = 0,
	RTC_MIN,
	RTC_HOUR,
	RTC_WEEKDAY,
	RTC_DATE,
	RTC_MONTH,
	RTC_YEAR,
	NR_RTC_CNT_REGS,
};

enum s2m_rtc_op {
	S2M_RTC_READ,
	S2M_RTC_WRITE_TIME,
	S2M_RTC_WRITE_ALARM,
};

struct s2m_rtc_info {
	struct device *dev;
	struct acpm_handle *acpm;
	struct rtc_device *rtc_dev;
	struct mutex lock;
	u8 update_reg;
	int irq;
	bool wake_enabled;
};

static int s2m_top_read_reg(struct s2m_rtc_info *info, u8 reg, u8 *val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->read_reg(info->acpm, S2MPU09_PMIC_CHAN,
			     S2MPU09_TOP_TYPE, reg, 0, val);
}

static int s2m_top_write_reg(struct s2m_rtc_info *info, u8 reg, u8 val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->write_reg(info->acpm, S2MPU09_PMIC_CHAN,
			      S2MPU09_TOP_TYPE, reg, 0, val);
}

static int s2m_pmic_read_reg(struct s2m_rtc_info *info, u8 reg, u8 *val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->read_reg(info->acpm, S2MPU09_PMIC_CHAN,
			     S2MPU09_PMIC_TYPE, reg, 0, val);
}

static int s2m_pmic_write_reg(struct s2m_rtc_info *info, u8 reg, u8 val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->write_reg(info->acpm, S2MPU09_PMIC_CHAN,
			      S2MPU09_PMIC_TYPE, reg, 0, val);
}

static int s2m_pmic_bulk_read(struct s2m_rtc_info *info, u8 reg, u8 count,
			      u8 *buf)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->bulk_read(info->acpm, S2MPU09_PMIC_CHAN,
			      S2MPU09_PMIC_TYPE, reg, 0, count, buf);
}

static int s2m_pmic_bulk_write(struct s2m_rtc_info *info, u8 reg, u8 count,
			       const u8 *buf)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->bulk_write(info->acpm, S2MPU09_PMIC_CHAN,
			       S2MPU09_PMIC_TYPE, reg, 0, count, buf);
}

static int s2m_rtc_read_reg(struct s2m_rtc_info *info, u8 reg, u8 *val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->read_reg(info->acpm, S2MPU09_PMIC_CHAN,
			     S2MPU09_RTC_TYPE, reg, 0, val);
}

static int s2m_rtc_write_reg(struct s2m_rtc_info *info, u8 reg, u8 val)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->write_reg(info->acpm, S2MPU09_PMIC_CHAN,
			      S2MPU09_RTC_TYPE, reg, 0, val);
}

static int s2m_rtc_bulk_read(struct s2m_rtc_info *info, u8 reg, u8 count, u8 *buf)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->bulk_read(info->acpm, S2MPU09_PMIC_CHAN,
			      S2MPU09_RTC_TYPE, reg, 0, count, buf);
}

static int s2m_rtc_bulk_write(struct s2m_rtc_info *info, u8 reg, u8 count,
			      const u8 *buf)
{
	const struct acpm_pmic_ops *ops = &info->acpm->ops.pmic_ops;

	return ops->bulk_write(info->acpm, S2MPU09_PMIC_CHAN,
			       S2MPU09_RTC_TYPE, reg, 0, count, buf);
}

static void s2m_data_to_tm(const u8 *data, struct rtc_time *tm)
{
	tm->tm_sec = data[RTC_SEC] & 0x7f;
	tm->tm_min = data[RTC_MIN] & 0x7f;
	tm->tm_hour = data[RTC_HOUR] & 0x1f;
	tm->tm_wday = __fls(data[RTC_WEEKDAY] & 0x7f);
	tm->tm_mday = data[RTC_DATE] & 0x1f;
	tm->tm_mon = (data[RTC_MONTH] & 0x0f) - 1;
	tm->tm_year = (data[RTC_YEAR] & 0x7f) + 100;
	tm->tm_yday = 0;
	tm->tm_isdst = 0;
}

static int s2m_tm_to_data(const struct rtc_time *tm, u8 *data)
{
	if (tm->tm_year < 100)
		return -EINVAL;

	data[RTC_SEC] = tm->tm_sec;
	data[RTC_MIN] = tm->tm_min;
	if (tm->tm_hour >= 12)
		data[RTC_HOUR] = tm->tm_hour | HOUR_PM_MASK;
	else
		data[RTC_HOUR] = tm->tm_hour;
	data[RTC_WEEKDAY] = BIT(tm->tm_wday);
	data[RTC_DATE] = tm->tm_mday;
	data[RTC_MONTH] = tm->tm_mon + 1;
	data[RTC_YEAR] = tm->tm_year - 100;

	return 0;
}

static int s2m_rtc_update(struct s2m_rtc_info *info, enum s2m_rtc_op op)
{
	u8 data = info->update_reg;
	int ret;

	switch (op) {
	case S2M_RTC_READ:
		data |= RTC_RUDR_MASK;
		break;
	case S2M_RTC_WRITE_TIME:
		data |= RTC_WUDR_MASK_REV;
		break;
	case S2M_RTC_WRITE_ALARM:
		data |= RTC_AUDR_MASK_REV;
		break;
	default:
		return -EINVAL;
	}

	ret = s2m_rtc_write_reg(info, S2MP_RTC_REG_UPDATE, data);
	if (ret < 0)
		dev_err(info->dev, "failed to write update reg(%d, %u)\n",
			ret, data);
	else
		usleep_range(1000, 1100);

	return ret;
}

static int s2m_rtc_read_time(struct device *dev, struct rtc_time *tm)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);
	u8 data[NR_RTC_CNT_REGS];
	int ret;

	mutex_lock(&info->lock);
	ret = s2m_rtc_update(info, S2M_RTC_READ);
	if (ret < 0)
		goto out;

	ret = s2m_rtc_bulk_read(info, S2MP_RTC_REG_SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0) {
		dev_err(info->dev, "failed to read time reg(%d)\n", ret);
		goto out;
	}

	s2m_data_to_tm(data, tm);
	ret = rtc_valid_tm(tm);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static int s2m_rtc_set_time(struct device *dev, struct rtc_time *tm)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);
	u8 data[NR_RTC_CNT_REGS];
	int ret;

	ret = s2m_tm_to_data(tm, data);
	if (ret < 0)
		return ret;

	mutex_lock(&info->lock);
	ret = s2m_rtc_bulk_write(info, S2MP_RTC_REG_SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0) {
		dev_err(info->dev, "failed to write time reg(%d)\n", ret);
		goto out;
	}

	ret = s2m_rtc_update(info, S2M_RTC_WRITE_TIME);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static int s2m_rtc_set_alarm_irq_mask(struct s2m_rtc_info *info, bool enable)
{
	u8 int2m;
	int ret;

	ret = s2m_pmic_read_reg(info, S2MPU09_PMIC_REG_INT2M, &int2m);
	if (ret < 0)
		return ret;

	if (enable)
		int2m &= ~S2MPU09_PMIC_RTCA0_MASK;
	else
		int2m |= S2MPU09_PMIC_RTCA0_MASK;

	return s2m_pmic_write_reg(info, S2MPU09_PMIC_REG_INT2M, int2m);
}

static int s2m_rtc_read_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);
	u8 data[NR_RTC_CNT_REGS];
	u8 status2 = 0;
	int ret, i;

	mutex_lock(&info->lock);
	ret = s2m_rtc_update(info, S2M_RTC_READ);
	if (ret < 0)
		goto out;

	ret = s2m_rtc_bulk_read(info, S2MP_RTC_REG_A0SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0) {
		dev_err(info->dev, "failed to read alarm reg(%d)\n", ret);
		goto out;
	}

	s2m_data_to_tm(data, &alrm->time);
	alrm->enabled = 0;
	for (i = 0; i < NR_RTC_CNT_REGS; i++) {
		if (data[i] & ALARM_ENABLE_MASK) {
			alrm->enabled = 1;
			break;
		}
	}

	ret = s2m_pmic_read_reg(info, S2MPU09_PMIC_REG_STATUS2, &status2);
	if (ret < 0)
		goto out;

	alrm->pending = !!(status2 & S2MPU09_PMIC_RTCA0_MASK);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static int s2m_rtc_alarm_irq_enable(struct device *dev, unsigned int enabled)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);
	int ret;

	if (info->irq <= 0)
		return -EINVAL;

	mutex_lock(&info->lock);
	ret = s2m_rtc_set_alarm_irq_mask(info, !!enabled);
	mutex_unlock(&info->lock);
	return ret;
}

static int s2m_rtc_set_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);
	u8 data[NR_RTC_CNT_REGS];
	int ret, i;

	if (info->irq <= 0)
		return -EINVAL;

	ret = s2m_tm_to_data(&alrm->time, data);
	if (ret < 0)
		return ret;

	mutex_lock(&info->lock);
	ret = s2m_rtc_bulk_read(info, S2MP_RTC_REG_A0SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0)
		goto out;
	for (i = 0; i < NR_RTC_CNT_REGS; i++)
		data[i] &= ~ALARM_ENABLE_MASK;
	ret = s2m_rtc_bulk_write(info, S2MP_RTC_REG_A0SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0)
		goto out;
	ret = s2m_rtc_update(info, S2M_RTC_WRITE_ALARM);
	if (ret < 0)
		goto out;

	ret = s2m_tm_to_data(&alrm->time, data);
	if (ret < 0)
		goto out;
	if (alrm->enabled) {
		for (i = 0; i < NR_RTC_CNT_REGS; i++) {
			if (i == RTC_WEEKDAY)
				continue;
			data[i] |= ALARM_ENABLE_MASK;
		}
	}

	ret = s2m_rtc_bulk_write(info, S2MP_RTC_REG_A0SEC, NR_RTC_CNT_REGS, data);
	if (ret < 0) {
		dev_err(info->dev, "failed to write alarm reg(%d)\n", ret);
		goto out;
	}

	ret = s2m_rtc_update(info, S2M_RTC_WRITE_ALARM);
	if (ret < 0)
		goto out;

	ret = s2m_rtc_set_alarm_irq_mask(info, !!alrm->enabled);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static irqreturn_t s2m_rtc_alarm_irq(int irq, void *data)
{
	struct s2m_rtc_info *info = data;
	u8 intsrc = 0;
	u8 int_regs[S2MPU09_PMIC_NR_INT_REGS] = { 0 };
	int ret;

	ret = s2m_top_read_reg(info, S2MPU09_TOP_REG_INTSRC, &intsrc);
	if (ret < 0 || !(intsrc & S2MPU09_IRQSRC_PMIC))
		return IRQ_NONE;

	ret = s2m_pmic_bulk_read(info, S2MPU09_PMIC_REG_INT1,
				 S2MPU09_PMIC_NR_INT_REGS, int_regs);
	if (ret < 0)
		return IRQ_NONE;

	if (int_regs[S2MPU09_PMIC_INT2_IDX] & S2MPU09_PMIC_RTCA0_MASK) {
		rtc_update_irq(info->rtc_dev, 1, RTC_IRQF | RTC_AF);
		pm_wakeup_event(info->dev, 500);
	}

	return IRQ_HANDLED;
}

static const struct rtc_class_ops s2m_rtc_ops = {
	.read_time = s2m_rtc_read_time,
	.set_time = s2m_rtc_set_time,
	.read_alarm = s2m_rtc_read_alarm,
	.set_alarm = s2m_rtc_set_alarm,
	.alarm_irq_enable = s2m_rtc_alarm_irq_enable,
};

static const struct rtc_class_ops s2m_rtc_ops_no_alarm = {
	.read_time = s2m_rtc_read_time,
	.set_time = s2m_rtc_set_time,
};

static int s2m_rtc_init_reg(struct s2m_rtc_info *info)
{
	u8 update_val, ctrl_val, capsel_val;
	int ret;

	ret = s2m_rtc_read_reg(info, S2MP_RTC_REG_UPDATE, &update_val);
	if (ret < 0)
		return ret;

	info->update_reg = update_val & ~(RTC_WUDR_MASK_REV | RTC_FREEZE_MASK |
					  RTC_RUDR_MASK | RTC_AUDR_MASK_REV);

	ret = s2m_rtc_write_reg(info, S2MP_RTC_REG_UPDATE, info->update_reg);
	if (ret < 0)
		return ret;

	ret = s2m_rtc_update(info, S2M_RTC_READ);
	if (ret < 0)
		return ret;

	ret = s2m_rtc_read_reg(info, S2MP_RTC_REG_CTRL, &ctrl_val);
	if (ret < 0)
		return ret;

	ret = s2m_rtc_read_reg(info, S2MP_RTC_REG_CAPSEL, &capsel_val);
	if (ret < 0)
		return ret;

	if ((ctrl_val & MODEL24_MASK) && ((capsel_val & 0xf0) == 0xf0))
		return 0;

	ret = s2m_rtc_write_reg(info, S2MP_RTC_REG_CTRL, MODEL24_MASK);
	if (ret < 0)
		return ret;

	ret = s2m_rtc_update(info, S2M_RTC_WRITE_ALARM);
	if (ret < 0)
		return ret;

	capsel_val |= 0xf0;
	ret = s2m_rtc_write_reg(info, S2MP_RTC_REG_CAPSEL, capsel_val);
	if (ret < 0)
		return ret;

	{
		struct rtc_time init_tm = {
			.tm_sec = 0,
			.tm_min = 0,
			.tm_hour = 12,
			.tm_mday = 1,
			.tm_mon = 0,
			.tm_year = 119, /* 2019-01-01 */
			.tm_wday = 2,
		};

		dev_info(info->dev, "initializing cleared S2MPU09 RTC\n");
		return s2m_rtc_set_time(info->dev, &init_tm);
	}
}

static int s2m_rtc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct s2m_rtc_info *info;
	struct acpm_handle *acpm;
	int ret;

	acpm = devm_acpm_get_by_node(dev, dev->parent->of_node);
	if (IS_ERR(acpm))
		return dev_err_probe(dev, PTR_ERR(acpm),
				     "failed to get ACPM handle\n");

	info = devm_kzalloc(dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	mutex_init(&info->lock);
	info->dev = dev;
	info->acpm = acpm;
	platform_set_drvdata(pdev, info);

	ret = s2m_rtc_init_reg(info);
	if (ret < 0)
		return dev_err_probe(dev, ret, "failed to init S2MPU09 RTC\n");

	info->rtc_dev = devm_rtc_allocate_device(dev);
	if (IS_ERR(info->rtc_dev))
		return PTR_ERR(info->rtc_dev);

	info->rtc_dev->range_min = RTC_TIMESTAMP_BEGIN_2000;
	info->rtc_dev->range_max = RTC_TIMESTAMP_END_2099;

	info->irq = platform_get_irq_optional(pdev, 0);
	if (info->irq > 0) {
		u8 int_masks[S2MPU09_PMIC_NR_INT_REGS];
		u8 intsrc_mask = 0;

		if (!s2m_top_read_reg(info, S2MPU09_TOP_REG_INTSRC_MASK,
				      &intsrc_mask) &&
		    !s2m_pmic_bulk_read(info, S2MPU09_PMIC_REG_INT1M,
					S2MPU09_PMIC_NR_INT_REGS, int_masks)) {
			u8 all_masked[S2MPU09_PMIC_NR_INT_REGS] = {
				0xff, 0xff, 0xff, 0xff, 0xff
			};

			dev_info(dev, "PMIC intsrc_mask=0x%02x intm=%*ph\n",
				 intsrc_mask, S2MPU09_PMIC_NR_INT_REGS,
				 int_masks);
			s2m_pmic_bulk_write(info, S2MPU09_PMIC_REG_INT1M,
					    S2MPU09_PMIC_NR_INT_REGS,
					    all_masked);
			s2m_pmic_bulk_read(info, S2MPU09_PMIC_REG_INT1,
					   S2MPU09_PMIC_NR_INT_REGS, int_masks);
			intsrc_mask &= ~S2MPU09_IRQSRC_PMIC;
			s2m_top_write_reg(info, S2MPU09_TOP_REG_INTSRC_MASK,
					  intsrc_mask);

			ret = devm_request_threaded_irq(dev, info->irq, NULL,
							s2m_rtc_alarm_irq,
							IRQF_TRIGGER_LOW |
							IRQF_ONESHOT,
							dev_name(dev), info);
			if (ret) {
				dev_warn(dev,
					 "failed to request RTC alarm irq %d: %d\n",
					 info->irq, ret);
				info->irq = -1;
			} else {
				device_init_wakeup(dev, true);
			}
		} else {
			dev_warn(dev, "ACPM TOP/PMIC int regs unavailable, disabling alarm\n");
			info->irq = -1;
		}
	}

	if (info->irq > 0) {
		info->rtc_dev->ops = &s2m_rtc_ops;
		clear_bit(RTC_FEATURE_UPDATE_INTERRUPT, info->rtc_dev->features);
		dev_info(dev, "S2MPU09 RTC alarm enabled (irq=%d)\n", info->irq);
	} else {
		info->rtc_dev->ops = &s2m_rtc_ops_no_alarm;
		clear_bit(RTC_FEATURE_ALARM, info->rtc_dev->features);
		clear_bit(RTC_FEATURE_UPDATE_INTERRUPT, info->rtc_dev->features);
	}

	return devm_rtc_register_device(info->rtc_dev);
}

static int s2m_rtc_suspend(struct device *dev)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);

	if (info->irq > 0 && device_may_wakeup(dev) && !info->wake_enabled) {
		enable_irq_wake(info->irq);
		info->wake_enabled = true;
	}
	return 0;
}

static int s2m_rtc_resume(struct device *dev)
{
	struct s2m_rtc_info *info = dev_get_drvdata(dev);

	if (info->wake_enabled) {
		disable_irq_wake(info->irq);
		info->wake_enabled = false;
	}
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(s2m_rtc_pm_ops, s2m_rtc_suspend, s2m_rtc_resume);

static const struct of_device_id s2m_rtc_of_match[] = {
	{ .compatible = "samsung,s2mpu09-rtc" },
	{ }
};
MODULE_DEVICE_TABLE(of, s2m_rtc_of_match);

static struct platform_driver s2m_rtc_driver = {
	.probe = s2m_rtc_probe,
	.driver = {
		.name = "s2mpu09-rtc",
		.of_match_table = s2m_rtc_of_match,
		.pm = pm_sleep_ptr(&s2m_rtc_pm_ops),
	},
};
module_platform_driver(s2m_rtc_driver);

MODULE_DESCRIPTION("Samsung S2MPU09 PMIC RTC driver");
MODULE_LICENSE("GPL");
