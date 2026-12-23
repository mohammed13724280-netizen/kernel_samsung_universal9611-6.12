// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright 2020 Samsung Electronics Co., Ltd.
 * Copyright 2020 Google LLC.
 * Copyright 2024 Linaro Ltd.
 */

#include <linux/bitops.h>
#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/mailbox_controller.h>
#include <linux/mailbox/exynos-message.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#define EXYNOS_MBOX_INTMR0_MASK		GENMASK(15, 0)
#define EXYNOS_MBOX_INTGR1_MASK		GENMASK(15, 0)

#define EXYNOS_MBOX_CHAN_COUNT		HWEIGHT32(EXYNOS_MBOX_INTGR1_MASK)

struct exynos_mbox_soc_data {
	unsigned int intmr0;
	unsigned int intgr0;
	unsigned int intgr1;
	unsigned int intmr1;
	unsigned int intcr1;
	unsigned int intsr1;
	bool mask_intmr0;
};

static const struct exynos_mbox_soc_data exynos_mbox_gs101 = {
	.intmr0 = 0x28,
	.intgr1 = 0x40,
	.intmr1 = 0x48,
	.intcr1 = 0x44,
	.intsr1 = 0x4c,
	.mask_intmr0 = true,
};

static const struct exynos_mbox_soc_data exynos_mbox_exynos9610 = {
	.intmr0 = 0x10,
	.intgr0 = 0x08,
	.intgr1 = 0x1c,
	.intmr1 = 0x24,
	.intcr1 = 0x20,
	.intsr1 = 0x28,
};

struct exynos_mbox {
	void __iomem *regs;
	struct mbox_controller *mbox;
	struct mbox_chan *chans;
	const struct exynos_mbox_soc_data *soc;
	struct clk *pclk;
	int irq;
	atomic_t irq_status;
	u32 poll_mask;
	spinlock_t lock;
};

static int exynos_mbox_send_data(struct mbox_chan *chan, void *data)
{
	struct device *dev = chan->mbox->dev;
	struct exynos_mbox *exynos_mbox = dev_get_drvdata(dev);
	struct exynos_mbox_msg *msg = data;
	unsigned long flags;
	u32 mask;

	if (msg->chan_id >= exynos_mbox->mbox->num_chans) {
		dev_err(dev, "Invalid channel ID %d\n", msg->chan_id);
		return -EINVAL;
	}

	if (msg->chan_type != EXYNOS_MBOX_CHAN_TYPE_DOORBELL) {
		dev_err(dev, "Unsupported channel type [%d]\n", msg->chan_type);
		return -EINVAL;
	}

	spin_lock_irqsave(&exynos_mbox->lock, flags);
	mask = readl(exynos_mbox->regs + exynos_mbox->soc->intmr1);
	if (!(exynos_mbox->poll_mask & BIT(msg->chan_id)) &&
	    (mask & BIT(msg->chan_id)))
		writel(mask & ~BIT(msg->chan_id),
		       exynos_mbox->regs + exynos_mbox->soc->intmr1);
	spin_unlock_irqrestore(&exynos_mbox->lock, flags);

	if (exynos_mbox->soc->intgr0)
		writel(BIT(msg->chan_id) << 16,
		       exynos_mbox->regs + exynos_mbox->soc->intgr0);
	else
		writel(BIT(msg->chan_id),
		       exynos_mbox->regs + exynos_mbox->soc->intgr1);

	return 0;
}

static int exynos_mbox_startup(struct mbox_chan *chan)
{
	struct exynos_mbox *exynos_mbox = dev_get_drvdata(chan->mbox->dev);
	unsigned long idx, flags;
	u32 mask;

	idx = chan - exynos_mbox->chans;
	spin_lock_irqsave(&exynos_mbox->lock, flags);
	if (!(exynos_mbox->poll_mask & BIT(idx))) {
		mask = readl(exynos_mbox->regs + exynos_mbox->soc->intmr1);
		mask &= ~BIT(idx);
		writel(mask, exynos_mbox->regs + exynos_mbox->soc->intmr1);
	}
	spin_unlock_irqrestore(&exynos_mbox->lock, flags);

	return 0;
}

static irqreturn_t exynos_mbox_irq(int irq, void *data)
{
	struct exynos_mbox *exynos_mbox = data;
	u32 status;

	status = readl(exynos_mbox->regs + exynos_mbox->soc->intsr1);
	status &= ~exynos_mbox->poll_mask;
	if (!status)
		return IRQ_NONE;

	writel(status, exynos_mbox->regs + exynos_mbox->soc->intcr1);
	atomic_or(status, &exynos_mbox->irq_status);

	return IRQ_WAKE_THREAD;
}

static irqreturn_t exynos_mbox_irq_thread(int irq, void *data)
{
	struct exynos_mbox *exynos_mbox = data;
	u32 pending = atomic_xchg(&exynos_mbox->irq_status, 0);
	unsigned int bit;

	for (bit = 0; bit < exynos_mbox->mbox->num_chans; bit++) {
		if (!(pending & BIT(bit)) || !exynos_mbox->chans[bit].cl)
			continue;

		mbox_chan_received_data(&exynos_mbox->chans[bit], NULL);
	}

	return IRQ_HANDLED;
}

u32 exynos_mbox_int_status(struct mbox_chan *chan)
{
	struct exynos_mbox *exynos_mbox;

	if (!chan || !chan->mbox || !chan->mbox->dev)
		return 0;

	exynos_mbox = dev_get_drvdata(chan->mbox->dev);
	if (!exynos_mbox)
		return 0;

	return readl(exynos_mbox->regs + exynos_mbox->soc->intsr1);
}
EXPORT_SYMBOL_GPL(exynos_mbox_int_status);

void exynos_mbox_chan_ack(struct mbox_chan *chan, unsigned int chan_id)
{
	struct exynos_mbox *exynos_mbox;

	if (!chan || !chan->mbox || !chan->mbox->dev)
		return;

	exynos_mbox = dev_get_drvdata(chan->mbox->dev);
	if (!exynos_mbox || chan_id >= EXYNOS_MBOX_CHAN_COUNT)
		return;

	writel(BIT(chan_id), exynos_mbox->regs + exynos_mbox->soc->intcr1);
}
EXPORT_SYMBOL_GPL(exynos_mbox_chan_ack);

void exynos_mbox_chan_set_poll(struct mbox_chan *chan, unsigned int chan_id,
			       bool poll)
{
	struct exynos_mbox *exynos_mbox;
	unsigned long flags;
	u32 mask;

	if (!chan || !chan->mbox || !chan->mbox->dev)
		return;

	exynos_mbox = dev_get_drvdata(chan->mbox->dev);
	if (!exynos_mbox || chan_id >= EXYNOS_MBOX_CHAN_COUNT)
		return;

	spin_lock_irqsave(&exynos_mbox->lock, flags);
	mask = readl(exynos_mbox->regs + exynos_mbox->soc->intmr1);
	if (poll) {
		exynos_mbox->poll_mask |= BIT(chan_id);
		mask |= BIT(chan_id);
	} else {
		exynos_mbox->poll_mask &= ~BIT(chan_id);
		mask &= ~BIT(chan_id);
	}
	writel(mask, exynos_mbox->regs + exynos_mbox->soc->intmr1);
	spin_unlock_irqrestore(&exynos_mbox->lock, flags);
}
EXPORT_SYMBOL_GPL(exynos_mbox_chan_set_poll);

static const struct mbox_chan_ops exynos_mbox_chan_ops = {
	.send_data = exynos_mbox_send_data,
	.startup = exynos_mbox_startup,
};

static struct mbox_chan *exynos_mbox_of_xlate(struct mbox_controller *mbox,
					      const struct of_phandle_args *sp)
{
	int i;

	if (sp->args_count != 0)
		return ERR_PTR(-EINVAL);

	for (i = 0; i < mbox->num_chans; i++)
		if (mbox->chans[i].cl == NULL)
			return &mbox->chans[i];
	return ERR_PTR(-EINVAL);
}

static const struct of_device_id exynos_mbox_match[] = {
	{ .compatible = "google,gs101-mbox", .data = &exynos_mbox_gs101 },
	{ .compatible = "samsung,exynos9610-mbox",
	  .data = &exynos_mbox_exynos9610 },
	{ .compatible = "samsung,exynos9611-mbox",
	  .data = &exynos_mbox_exynos9610 },
	{},
};
MODULE_DEVICE_TABLE(of, exynos_mbox_match);

static int exynos_mbox_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct exynos_mbox *exynos_mbox;
	struct mbox_controller *mbox;
	struct mbox_chan *chans;
	int i, ret;

	exynos_mbox = devm_kzalloc(dev, sizeof(*exynos_mbox), GFP_KERNEL);
	if (!exynos_mbox)
		return -ENOMEM;

	spin_lock_init(&exynos_mbox->lock);

	mbox = devm_kzalloc(dev, sizeof(*mbox), GFP_KERNEL);
	if (!mbox)
		return -ENOMEM;

	chans = devm_kcalloc(dev, EXYNOS_MBOX_CHAN_COUNT, sizeof(*chans),
			     GFP_KERNEL);
	if (!chans)
		return -ENOMEM;

	exynos_mbox->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(exynos_mbox->regs))
		return PTR_ERR(exynos_mbox->regs);

	exynos_mbox->soc = of_device_get_match_data(dev);
	if (!exynos_mbox->soc)
		return dev_err_probe(dev, -EINVAL, "Missing SoC data.\n");

	exynos_mbox->pclk = devm_clk_get_optional_enabled(dev, "pclk");
	if (IS_ERR(exynos_mbox->pclk))
		return dev_err_probe(dev, PTR_ERR(exynos_mbox->pclk),
				     "Failed to enable clock.\n");

	mbox->num_chans = EXYNOS_MBOX_CHAN_COUNT;
	mbox->chans = chans;
	mbox->dev = dev;
	mbox->ops = &exynos_mbox_chan_ops;
	mbox->of_xlate = exynos_mbox_of_xlate;

	for (i = 0; i < EXYNOS_MBOX_CHAN_COUNT; i++)
		chans[i].mbox = mbox;

	exynos_mbox->mbox = mbox;
	exynos_mbox->chans = chans;

	platform_set_drvdata(pdev, exynos_mbox);

	if (exynos_mbox->soc->mask_intmr0)
		writel(EXYNOS_MBOX_INTMR0_MASK,
		       exynos_mbox->regs + exynos_mbox->soc->intmr0);

	writel(EXYNOS_MBOX_INTGR1_MASK,
	       exynos_mbox->regs + exynos_mbox->soc->intmr1);

	exynos_mbox->irq = platform_get_irq_optional(pdev, 0);
	if (exynos_mbox->irq > 0) {
		ret = devm_request_threaded_irq(dev, exynos_mbox->irq,
						exynos_mbox_irq,
						exynos_mbox_irq_thread,
						IRQF_ONESHOT, dev_name(dev),
						exynos_mbox);
		if (ret)
			return dev_err_probe(dev, ret,
					     "Failed to request IRQ.\n");
	}

	return devm_mbox_controller_register(dev, mbox);
}

static struct platform_driver exynos_mbox_driver = {
	.probe	= exynos_mbox_probe,
	.driver	= {
		.name = "exynos-acpm-mbox",
		.of_match_table	= exynos_mbox_match,
	},
};
module_platform_driver(exynos_mbox_driver);

MODULE_AUTHOR("Tudor Ambarus <tudor.ambarus@linaro.org>");
MODULE_DESCRIPTION("Samsung Exynos mailbox driver");
MODULE_LICENSE("GPL");
