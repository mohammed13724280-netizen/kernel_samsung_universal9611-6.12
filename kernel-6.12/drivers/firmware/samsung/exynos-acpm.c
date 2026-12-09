// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright 2020 Samsung Electronics Co., Ltd.
 * Copyright 2020 Google LLC.
 * Copyright 2024 Linaro Ltd.
 */

#include <linux/bitfield.h>
#include <linux/bitmap.h>
#include <linux/bits.h>
#include <linux/cleanup.h>
#include <linux/completion.h>
#include <linux/container_of.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/firmware/samsung/exynos-acpm-protocol.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/jiffies.h>
#include <linux/ktime.h>
#include <linux/mailbox/exynos-message.h>
#include <linux/mailbox_client.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/math.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/types.h>

#include "exynos-acpm.h"
#include "exynos-acpm-pmic.h"
#include "exynos-acpm-fw.h"

#define ACPM_EXYNOS9610_TIMER_APM_PHYS	0x11820000
#define ACPM_EXYNOS9610_TIMER_APM_SIZE	0x1000
#define ACPM_EXYNOS9610_TIMER_APM_TCVR	0x0008
#define ACPM_EXYNOS9610_TIMER_CNT	0xFFFF
#define ACPM_EXYNOS9610_NUM_TIMESTAMPS	32
#define ACPM_EXYNOS9610_SRAM_SAFE_MIN	0x5970
#define ACPM_EXYNOS9610_SRAM_SIZE	0x15000
#define ACPM_IPC_PROTOCOL_ID_SHIFT	26
#define ACPM_IPC_PROTOCOL_DP_D		BIT(24)
#define ACPM_IPC_PROTOCOL_DP_A		BIT(25)
#define ACPM_PLUGIN_ENTRY_SIZE		48

#define ACPM_PROTOCOL_SEQNUM		GENMASK(21, 16)

#define ACPM_POLL_TIMEOUT_US		(100 * USEC_PER_MSEC)
#define ACPM_TX_TIMEOUT_US		500000

#define ACPM_GS101_INITDATA_BASE	0xa000
#define ACPM_EXYNOS9610_INITDATA_BASE	0x6f00

#define ACPM_CHAN_TYPE_QUEUE		1
#define ACPM_CHAN_TYPE_BUFFER		2

struct acpm_shmem {
	u32 reserved[2];
	u32 chans;
	u32 reserved1[3];
	u32 num_chans;
};

struct acpm_chan_shmem {
	u32 id;
	u32 reserved[2];
	u32 type;
	u32 rx_rear;
	u32 rx_front;
	u32 rx_base;
	u32 reserved1[3];
	u32 tx_rear;
	u32 tx_front;
	u32 tx_base;
	u32 qlen;
	u32 mlen;
	u32 reserved2[2];
	u32 poll_completion;
};

struct acpm_queue {
	void __iomem *rear;
	void __iomem *front;
	void __iomem *base;
};

struct acpm_rx_data {
	u32 *cmd;
	size_t n_cmd;
	size_t rxcnt;
};

#define ACPM_SEQNUM_MAX    64

struct acpm_chan {
	struct mbox_client cl;
	struct mbox_chan *chan;
	struct acpm_info *acpm;
	struct acpm_queue tx;
	struct acpm_queue rx;
	struct mutex tx_lock;
	struct mutex rx_lock;

	unsigned int qlen;
	unsigned int mlen;
	u32 type;
	u8 seqnum;
	u8 id;
	bool poll_completion;

	struct completion irq_done;
	DECLARE_BITMAP(bitmap_seqnum, ACPM_SEQNUM_MAX - 1);
	struct acpm_rx_data rx_data[ACPM_SEQNUM_MAX];
};

struct acpm_info {
	struct acpm_shmem __iomem *shmem;
	void __iomem *sram_base;
	void __iomem *timer_base;
	struct acpm_chan *chans;
	struct device *dev;
	struct acpm_handle handle;
	struct delayed_work log_work;
	u32 num_chans;
	bool is_exynos9610;
};

struct acpm_match_data {
	loff_t initdata_base;
};

#define client_to_acpm_chan(c) container_of(c, struct acpm_chan, cl)
#define handle_to_acpm_info(h) container_of(h, struct acpm_info, handle)

static void acpm_get_saved_rx(struct acpm_chan *achan,
			      const struct acpm_xfer *xfer, u32 tx_seqnum)
{
	const struct acpm_rx_data *rx_data = &achan->rx_data[tx_seqnum - 1];
	u32 rx_seqnum;

	if (!rx_data->rxcnt)
		return;

	rx_seqnum = FIELD_GET(ACPM_PROTOCOL_SEQNUM, rx_data->cmd[0]);

	if (rx_seqnum == tx_seqnum) {
		memcpy(xfer->rxd, rx_data->cmd, xfer->rxlen);
		clear_bit(rx_seqnum - 1, achan->bitmap_seqnum);
	}
}

static int acpm_get_rx(struct acpm_chan *achan, const struct acpm_xfer *xfer)
{
	u32 rx_front, rx_seqnum, tx_seqnum, seqnum;
	const void __iomem *base, *addr;
	struct acpm_rx_data *rx_data;
	u32 i, val, mlen;
	bool rx_set = false;

	guard(mutex)(&achan->rx_lock);

	rx_front = readl(achan->rx.front);
	i = readl(achan->rx.rear);

	tx_seqnum = FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]);

	if (achan->type == ACPM_CHAN_TYPE_BUFFER) {
		val = readl(achan->rx.base);
		if (FIELD_GET(ACPM_PROTOCOL_SEQNUM, val) == tx_seqnum) {
			__ioread32_copy(xfer->rxd, achan->rx.base,
					xfer->rxlen / 4);
			clear_bit(tx_seqnum - 1, achan->bitmap_seqnum);
			exynos_mbox_chan_ack(achan->chan, achan->id);
		}
		return 0;
	}

	if (i == rx_front) {
		acpm_get_saved_rx(achan, xfer, tx_seqnum);
		return 0;
	}

	base = achan->rx.base;
	mlen = achan->mlen;

	do {
		addr = base + mlen * i;
		val = readl(addr);

		rx_seqnum = FIELD_GET(ACPM_PROTOCOL_SEQNUM, val);
		if (!rx_seqnum) {
			i = (i + 1) % achan->qlen;
			continue;
		}
		seqnum = rx_seqnum - 1;
		rx_data = &achan->rx_data[seqnum];

		if (rx_data->rxcnt) {
			if (rx_seqnum == tx_seqnum) {
				__ioread32_copy(xfer->rxd, addr,
						xfer->rxlen / 4);
				rx_set = true;
				clear_bit(seqnum, achan->bitmap_seqnum);
			} else {
				__ioread32_copy(rx_data->cmd, addr,
						rx_data->rxcnt);
			}
		} else {
			clear_bit(seqnum, achan->bitmap_seqnum);
		}

		i = (i + 1) % achan->qlen;
	} while (i != rx_front);

	writel(rx_front, achan->rx.rear);

	if (rx_set)
		exynos_mbox_chan_ack(achan->chan, achan->id);

	if (!rx_set)
		acpm_get_saved_rx(achan, xfer, tx_seqnum);

	return 0;
}

static void acpm_dump_fw_log(struct acpm_info *acpm)
{
	static bool dumped;
	void __iomem *sh = acpm->shmem;
	u32 r_off = readl(sh + 0x38);
	u32 f_off = readl(sh + 0x3c);
	u32 d_off = readl(sh + 0x40);
	u32 esize = readl(sh + 0x44);
	u32 elen = readl(sh + 0x48);
	u32 front, rear, idx;
	int i;

	if (dumped)
		return;
	dumped = true;

	dev_err(acpm->dev, "APM hdr: r=0x%x f=0x%x d=0x%x esz=%u elen=%u\n",
		r_off, f_off, d_off, esize, elen);
	if (!esize || !elen || d_off < 0x5970)
		return;

	front = readl(acpm->sram_base + f_off);
	rear = readl(acpm->sram_base + r_off);
	dev_err(acpm->dev, "APM log: f=%u r=%u d=0x%x esz=%u elen=%u\n",
		front, rear, d_off, esize, elen);

	idx = (front + elen - 20) % elen;
	for (i = 0; i < 20; i++) {
		void __iomem *e = acpm->sram_base + d_off + esize * idx;
		u32 hdr = readl(e);
		u32 str0 = readl(e + 4);
		u32 str1 = readl(e + 8);
		u32 val = readl(e + esize - 4);
		char buf[9] = {0};

		memcpy(buf, &str0, 4);
		if (esize >= 16)
			memcpy(buf + 4, &str1, 4);
		dev_err(acpm->dev, "APM[%u]: id=%u lv=%u \"%s\" val=0x%x\n",
			idx, (hdr >> 28) & 0xf, (hdr >> 27) & 1, buf, val);
		idx = (idx + 1) % elen;
	}

	for (i = 0; i < acpm->num_chans; i++) {
		struct acpm_chan *c = &acpm->chans[i];
		void __iomem *lo = acpm->sram_base + 0x5970;
		void __iomem *hi = acpm->sram_base + 0x15000;
		u32 tf = 0, tr = 0, rf = 0, rr = 0, rx0 = 0, rx1 = 0;

		if (c->tx.front >= lo && c->tx.front < hi)
			tf = readl(c->tx.front);
		if (c->tx.rear >= lo && c->tx.rear < hi)
			tr = readl(c->tx.rear);
		if (c->rx.front >= lo && c->rx.front < hi)
			rf = readl(c->rx.front);
		if (c->rx.rear >= lo && c->rx.rear < hi)
			rr = readl(c->rx.rear);
		if (c->rx.base >= lo && c->rx.base + 8 <= hi) {
			rx0 = readl(c->rx.base);
			rx1 = readl(c->rx.base + 4);
		}
		dev_err(acpm->dev,
			"ch%u: type=%u qlen=%u tf=%u tr=%u rf=%u rr=%u rx0=0x%x rx1=0x%x\n",
			c->id, c->type, c->qlen, tf, tr, rf, rr, rx0, rx1);
	}
}

static int acpm_dequeue_by_polling(struct acpm_chan *achan,
				   const struct acpm_xfer *xfer)
{
	struct device *dev = achan->acpm->dev;
	ktime_t timeout;
	u32 seqnum;
	int ret;

	seqnum = FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]);

	timeout = ktime_add_us(ktime_get(), ACPM_POLL_TIMEOUT_US);
	do {
		ret = acpm_get_rx(achan, xfer);
		if (ret)
			return ret;

		if (!test_bit(seqnum - 1, achan->bitmap_seqnum))
			return 0;

		udelay(20);
	} while (ktime_before(ktime_get(), timeout));

	dev_err(dev, "Timeout! ch:%u s:%u bitmap:%lx tx_f:%u tx_r:%u rx_f:%u rx_r:%u type:%u qlen:%u ints:%x.\n",
		achan->id, seqnum, achan->bitmap_seqnum[0],
		readl(achan->tx.front), readl(achan->tx.rear),
		readl(achan->rx.front), readl(achan->rx.rear),
		achan->type, achan->qlen, exynos_mbox_int_status(achan->chan));
	acpm_dump_fw_log(achan->acpm);

	return -ETIME;
}

static int acpm_wait_for_queue_slots(struct acpm_chan *achan, u32 next_tx_front)
{
	u32 val, ret;

	ret = readl_poll_timeout(achan->tx.rear, val, next_tx_front != val, 100,
				 ACPM_TX_TIMEOUT_US);
	if (ret)
		dev_err(achan->acpm->dev, "TX queue is full.\n");

	return ret;
}

static void acpm_prepare_xfer(struct acpm_chan *achan,
			      const struct acpm_xfer *xfer)
{
	struct acpm_rx_data *rx_data;
	u32 *txd = (u32 *)xfer->txd;

	do {
		if (++achan->seqnum == ACPM_SEQNUM_MAX)
			achan->seqnum = 1;
	} while (test_bit(achan->seqnum - 1, achan->bitmap_seqnum));

	txd[0] |= FIELD_PREP(ACPM_PROTOCOL_SEQNUM, achan->seqnum);

	rx_data = &achan->rx_data[achan->seqnum - 1];
	memset(rx_data->cmd, 0, sizeof(*rx_data->cmd) * rx_data->n_cmd);
	rx_data->rxcnt = xfer->rxlen / 4;

	set_bit(achan->seqnum - 1, achan->bitmap_seqnum);
}

static void acpm_rx_callback(struct mbox_client *cl, void *mesg)
{
	struct acpm_chan *achan = client_to_acpm_chan(cl);

	if (bitmap_empty(achan->bitmap_seqnum, ACPM_SEQNUM_MAX - 1)) {
		guard(mutex)(&achan->rx_lock);
		if (achan->type != ACPM_CHAN_TYPE_BUFFER)
			writel(readl(achan->rx.front), achan->rx.rear);
		exynos_mbox_chan_ack(achan->chan, achan->id);
		return;
	}

	complete(&achan->irq_done);
}

static int acpm_wait_for_message_response(struct acpm_chan *achan,
					  const struct acpm_xfer *xfer)
{
	u32 seqnum = FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]);
	unsigned long left;
	int ret;

	if (achan->poll_completion)
		return acpm_dequeue_by_polling(achan, xfer);

	left = wait_for_completion_timeout(&achan->irq_done,
					   msecs_to_jiffies(500));
	ret = acpm_get_rx(achan, xfer);
	if (ret)
		return ret;

	if (!test_bit(seqnum - 1, achan->bitmap_seqnum))
		return 0;

	if (!left)
		dev_dbg(achan->acpm->dev,
			"IRQ timeout on ch:%u s:%u, falling back to poll\n",
			achan->id, seqnum);

	return acpm_dequeue_by_polling(achan, xfer);
}

int acpm_do_xfer(struct acpm_handle *handle, const struct acpm_xfer *xfer)
{
	struct acpm_info *acpm = handle_to_acpm_info(handle);
	struct exynos_mbox_msg msg;
	struct acpm_chan *achan;
	u32 idx, tx_front;
	int ret;

	if (xfer->acpm_chan_id >= acpm->num_chans)
		return -EINVAL;

	achan = &acpm->chans[xfer->acpm_chan_id];

	if (!xfer->txd || xfer->txlen > achan->mlen || xfer->rxlen > achan->mlen)
		return -EINVAL;

	msg.chan_id = xfer->acpm_chan_id;
	msg.chan_type = EXYNOS_MBOX_CHAN_TYPE_DOORBELL;

	scoped_guard(mutex, &achan->tx_lock) {
		if (achan->type == ACPM_CHAN_TYPE_BUFFER) {
			tx_front = xfer->front_mode == ACPM_FRONT_VENDOR ?
				   (readl(achan->tx.front) + 1) % achan->qlen :
				   (readl(achan->tx.rear) + 1) % achan->qlen;
			idx = tx_front;
			acpm_prepare_xfer(achan, xfer);
			__iowrite32_copy(achan->tx.base, xfer->txd,
					 xfer->txlen / 4);
		} else {
			tx_front = readl(achan->tx.front);
			idx = (tx_front + 1) % achan->qlen;

			ret = acpm_wait_for_queue_slots(achan, idx);
			if (ret)
				return ret;

			acpm_prepare_xfer(achan, xfer);

			__iowrite32_copy(achan->tx.base + achan->mlen * tx_front,
					 xfer->txd, xfer->txlen / 4);
		}

		writel(idx, achan->tx.front);

		if (!achan->poll_completion)
			reinit_completion(&achan->irq_done);

		ret = mbox_send_message(achan->chan, (void *)&msg);
		if (ret < 0) {
			clear_bit(FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]) - 1,
				  achan->bitmap_seqnum);
			return ret;
		}

		mbox_client_txdone(achan->chan, 0);

		if (xfer->no_wait) {
			clear_bit(FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]) - 1,
				  achan->bitmap_seqnum);
			return 0;
		}

		ret = acpm_wait_for_message_response(achan, xfer);
		if (ret)
			clear_bit(FIELD_GET(ACPM_PROTOCOL_SEQNUM, xfer->txd[0]) - 1,
				  achan->bitmap_seqnum);

		return ret;
	}
}
EXPORT_SYMBOL_GPL(acpm_do_xfer);

int acpm_do_cmd(struct acpm_handle *handle, unsigned int acpm_chan_id,
		u32 *cmd, unsigned int words)
{
	struct acpm_xfer xfer = {
		.txd = cmd,
		.rxd = cmd,
		.txlen = words * sizeof(u32),
		.rxlen = words * sizeof(u32),
		.acpm_chan_id = acpm_chan_id,
	};

	if (!handle || !cmd || !words)
		return -EINVAL;

	return acpm_do_xfer(handle, &xfer);
}
EXPORT_SYMBOL_GPL(acpm_do_cmd);

static void acpm_chan_shmem_get_params(struct acpm_chan *achan,
				struct acpm_chan_shmem __iomem *chan_shmem)
{
	void __iomem *base = achan->acpm->sram_base;
	struct acpm_queue *rx = &achan->rx;
	struct acpm_queue *tx = &achan->tx;

	achan->mlen = readl(&chan_shmem->mlen);
	achan->poll_completion = readl(&chan_shmem->poll_completion);
	achan->id = readl(&chan_shmem->id);
	achan->type = readl(&chan_shmem->type);
	achan->qlen = readl(&chan_shmem->qlen);

	tx->base = base + readl(&chan_shmem->rx_base);
	tx->rear = base + readl(&chan_shmem->rx_rear);
	tx->front = base + readl(&chan_shmem->rx_front);

	rx->base = base + readl(&chan_shmem->tx_base);
	rx->rear = base + readl(&chan_shmem->tx_rear);
	rx->front = base + readl(&chan_shmem->tx_front);

	dev_vdbg(achan->acpm->dev, "ID = %d poll = %d, mlen = %d, qlen = %d\n",
		 achan->id, achan->poll_completion, achan->mlen, achan->qlen);
}

static int acpm_achan_alloc_cmds(struct acpm_chan *achan)
{
	struct device *dev = achan->acpm->dev;
	struct acpm_rx_data *rx_data;
	size_t cmd_size, n_cmd;
	int i;

	if (achan->mlen == 0)
		return 0;

	cmd_size = sizeof(*(achan->rx_data[0].cmd));
	n_cmd = DIV_ROUND_UP_ULL(achan->mlen, cmd_size);

	for (i = 0; i < ACPM_SEQNUM_MAX; i++) {
		rx_data = &achan->rx_data[i];
		rx_data->n_cmd = n_cmd;
		rx_data->cmd = devm_kcalloc(dev, n_cmd, cmd_size, GFP_KERNEL);
		if (!rx_data->cmd)
			return -ENOMEM;
	}

	return 0;
}

static void acpm_free_mbox_chans(void *data)
{
	struct acpm_info *acpm = data;
	int i;

	for (i = 0; i < acpm->num_chans; i++)
		if (!IS_ERR_OR_NULL(acpm->chans[i].chan))
			mbox_free_channel(acpm->chans[i].chan);
}

static int acpm_channels_init(struct acpm_info *acpm)
{
	struct acpm_shmem __iomem *shmem = acpm->shmem;
	struct acpm_chan_shmem __iomem *chans_shmem;
	struct device *dev = acpm->dev;
	int i, ret;

	acpm->num_chans = readl(&shmem->num_chans);
	acpm->chans = devm_kcalloc(dev, acpm->num_chans, sizeof(*acpm->chans),
				   GFP_KERNEL);
	if (!acpm->chans)
		return -ENOMEM;

	ret = devm_add_action_or_reset(dev, acpm_free_mbox_chans, acpm);
	if (ret)
		return dev_err_probe(dev, ret, "Failed to add mbox free action.\n");

	chans_shmem = acpm->sram_base + readl(&shmem->chans);

	for (i = 0; i < acpm->num_chans; i++) {
		struct acpm_chan_shmem __iomem *chan_shmem = &chans_shmem[i];
		struct acpm_chan *achan = &acpm->chans[i];
		struct mbox_client *cl = &achan->cl;

		achan->acpm = acpm;

		acpm_chan_shmem_get_params(achan, chan_shmem);

		ret = acpm_achan_alloc_cmds(achan);
		if (ret)
			return ret;

		mutex_init(&achan->rx_lock);
		mutex_init(&achan->tx_lock);
		init_completion(&achan->irq_done);

		cl->dev = dev;
		cl->rx_callback = acpm_rx_callback;

		achan->chan = mbox_request_channel(cl, 0);
		if (IS_ERR(achan->chan))
			return PTR_ERR(achan->chan);

		if (achan->poll_completion)
			exynos_mbox_chan_set_poll(achan->chan, achan->id, true);
	}

	return 0;
}

static void acpm_setup_ops(struct acpm_info *acpm)
{
	struct acpm_pmic_ops *pmic_ops = &acpm->handle.ops.pmic_ops;

	pmic_ops->read_reg = acpm_pmic_read_reg;
	pmic_ops->bulk_read = acpm_pmic_bulk_read;
	pmic_ops->write_reg = acpm_pmic_write_reg;
	pmic_ops->bulk_write = acpm_pmic_bulk_write;
	pmic_ops->update_reg = acpm_pmic_update_reg;
}

static struct acpm_info *acpm_inst;

static void acpm_exynos9610_timer_clear(struct acpm_info *acpm)
{
	if (acpm->timer_base)
		writel(ACPM_EXYNOS9610_TIMER_CNT,
		       acpm->timer_base + ACPM_EXYNOS9610_TIMER_APM_TCVR);
}

static void acpm_exynos9610_print_entry(struct acpm_info *acpm, u32 d_off,
					u32 esize, u32 idx, const char *tag)
{
	void __iomem *e = acpm->sram_base + d_off + esize * idx;
	u32 hdr = readl(e);
	u32 str0 = readl(e + 4);
	u32 str1 = readl(e + 8);
	u32 val = readl(e + esize - 4);
	char buf[9] = {0};

	memcpy(buf, &str0, 4);
	if (esize >= 16)
		memcpy(buf + 4, &str1, 4);

	pr_info("[ACPM_FW:%s] [%u] id=%u lv=%u t=%u:%u \"%s\" val=0x%08x\n",
		tag, idx, (hdr >> 28) & 0xf, (hdr >> 27) & 1,
		(hdr >> 22) & 0x1f, hdr & 0xffff, buf, val);
}

static void acpm_exynos9610_drain_logs(struct acpm_info *acpm, const char *tag,
				       bool dump_tail)
{
	void __iomem *sh = acpm->shmem;
	u32 r_off, f_off, d_off, esize, elen;
	u32 front, rear, count = 0;

	if (!acpm || !acpm->is_exynos9610 || !acpm->shmem)
		return;

	r_off = readl(sh + 0x38);
	f_off = readl(sh + 0x3c);
	d_off = readl(sh + 0x40);
	esize = readl(sh + 0x44);
	elen = readl(sh + 0x48);

	if (r_off < ACPM_EXYNOS9610_SRAM_SAFE_MIN || r_off >= ACPM_EXYNOS9610_SRAM_SIZE ||
	    f_off < ACPM_EXYNOS9610_SRAM_SAFE_MIN || f_off >= ACPM_EXYNOS9610_SRAM_SIZE ||
	    d_off < ACPM_EXYNOS9610_SRAM_SAFE_MIN || d_off >= ACPM_EXYNOS9610_SRAM_SIZE ||
	    esize < 12 || esize > 64 || !elen || elen > 1024 ||
	    d_off + esize * elen > ACPM_EXYNOS9610_SRAM_SIZE) {
		pr_info("[ACPM_FW:%s] bad hdr r=0x%x f=0x%x d=0x%x esz=%u elen=%u\n",
			tag, r_off, f_off, d_off, esize, elen);
		return;
	}

	front = readl(acpm->sram_base + f_off);
	rear = readl(acpm->sram_base + r_off);

	if (dump_tail) {
		pr_info("[ACPM_FW:%s] state f=%u r=%u d=0x%x esz=%u elen=%u ktime=%u\n",
			tag, front, rear, d_off, esize, elen,
			readl(acpm->sram_base + readl(sh + 0x34)));
	}

	if (front < elen && rear < elen) {
		if (tag && !strcmp(tag, "live")) {
			if (rear != front)
				writel(front, acpm->sram_base + r_off);
		} else {
			while (rear != front && count < elen) {
				acpm_exynos9610_print_entry(acpm, d_off, esize,
							    rear, tag);
				rear = (rear + 1) % elen;
				count++;
			}
			if (count)
				writel(rear, acpm->sram_base + r_off);
		}
	}

	if (dump_tail) {
		if (!count) {
			u32 tail_n = min_t(u32, elen, 32);
			u32 idx = (front + elen - tail_n) % elen;
			u32 i;

			for (i = 0; i < tail_n; i++) {
				acpm_exynos9610_print_entry(acpm, d_off, esize,
							    idx, tag);
				idx = (idx + 1) % elen;
			}
		}
		for (u32 i = 0; i < acpm->num_chans; i++) {
			struct acpm_chan *c = &acpm->chans[i];
			void __iomem *lo = acpm->sram_base + ACPM_EXYNOS9610_SRAM_SAFE_MIN;
			void __iomem *hi = acpm->sram_base + ACPM_EXYNOS9610_SRAM_SIZE;
			u32 tf = 0, tr = 0, rf = 0, rr = 0;

			if (c->tx.front >= lo && c->tx.front < hi)
				tf = readl(c->tx.front);
			if (c->tx.rear >= lo && c->tx.rear < hi)
				tr = readl(c->tx.rear);
			if (c->rx.front >= lo && c->rx.front < hi)
				rf = readl(c->rx.front);
			if (c->rx.rear >= lo && c->rx.rear < hi)
				rr = readl(c->rx.rear);
			pr_info("[ACPM_FW:%s] ch%u type=%u tf=%u tr=%u rf=%u rr=%u\n",
				tag, c->id, c->type, tf, tr, rf, rr);
		}
	}
}

void exynos_acpm_dump_logs(void)
{
	struct acpm_info *acpm = READ_ONCE(acpm_inst);

	if (acpm)
		acpm_exynos9610_drain_logs(acpm, "sleep", true);
}
EXPORT_SYMBOL_GPL(exynos_acpm_dump_logs);

static void acpm_exynos9610_log_work(struct work_struct *work)
{
	struct acpm_info *acpm = container_of(to_delayed_work(work),
					      struct acpm_info, log_work);
	void __iomem *initdata = (void __iomem *)acpm->shmem;
	u32 ktime_off = readl(initdata + 0x34);

	acpm_exynos9610_drain_logs(acpm, "live", false);

	if (ktime_off >= ACPM_EXYNOS9610_SRAM_SAFE_MIN &&
	    ktime_off < ACPM_EXYNOS9610_SRAM_SIZE) {
		u32 idx = readl(acpm->sram_base + ktime_off) + 1;

		if (idx >= ACPM_EXYNOS9610_NUM_TIMESTAMPS)
			idx = 0;
		writel(idx, acpm->sram_base + ktime_off);
	}

	acpm_exynos9610_timer_clear(acpm);
	schedule_delayed_work(&acpm->log_work, msecs_to_jiffies(500));
}

static void acpm_exynos9610_plugins_init(struct acpm_info *acpm)
{
	void __iomem *initdata = (void __iomem *)acpm->shmem;
	u32 plugins_off = readl(initdata + 0x00);
	u32 num_plugins = readl(initdata + 0x04);
	u32 i;

	dev_info(acpm->dev, "APM plugins: off=0x%x num=%u\n",
		 plugins_off, num_plugins);

	if (plugins_off < ACPM_EXYNOS9610_SRAM_SAFE_MIN ||
	    plugins_off >= ACPM_EXYNOS9610_SRAM_SIZE || num_plugins > 16)
		return;

	for (i = 0; i < num_plugins; i++) {
		void __iomem *p = acpm->sram_base + plugins_off +
				  i * ACPM_PLUGIN_ENTRY_SIZE;
		u32 id = readl(p + 0x00);
		u32 base_addr = readl(p + 0x04);
		u8 is_attached = readb(p + 0x20);
		u32 psize = readl(p + 0x24);
		u8 stay_attached = readb(p + 0x28);
		u32 fw_name_off = readl(p + 0x2c);
		char name[32] = "";

		if (fw_name_off >= ACPM_EXYNOS9610_SRAM_SAFE_MIN &&
		    fw_name_off + sizeof(name) <= ACPM_EXYNOS9610_SRAM_SIZE) {
			int j;

			for (j = 0; j < sizeof(name) - 1; j++) {
				name[j] = readb(acpm->sram_base + fw_name_off + j);
				if (!name[j])
					break;
			}
			name[sizeof(name) - 1] = '\0';
		}

		dev_info(acpm->dev,
			 "APM plugin[%u]: id=%u base=0x%x size=0x%x att=%u stay=%u fw=%s\n",
			 i, id, base_addr, psize, is_attached, stay_attached,
			 name[0] ? name : "(static)");

		if ((is_attached == 0 && stay_attached == 1) ||
		    (is_attached == 1 && stay_attached == 0)) {
			u32 cmd[4] = { 0 };
			int ret;

			if (is_attached == 0 && stay_attached == 1) {
				const u8 *fw_data = NULL;
				size_t fw_size = 0;
				u32 dst = base_addr & ~0x1U;

				if (id == 2 || strstr(name, "fvp")) {
					fw_data = exynos9610_acpm_fvp_fw;
					fw_size = sizeof(exynos9610_acpm_fvp_fw);
					if (!name[0])
						strscpy(name, "exynos9610_acpm_fvp.fw",
							sizeof(name));
				} else if (id == 4 || strstr(name, "tmu")) {
					fw_data = exynos9610_acpm_tmu_fw;
					fw_size = sizeof(exynos9610_acpm_tmu_fw);
					if (!name[0])
						strscpy(name, "exynos9610_acpm_tmu.fw",
							sizeof(name));
				} else {
					dev_warn(acpm->dev,
						 "APM plugin[%u]: unknown dynamic fw '%s'\n",
						 id, name);
					continue;
				}

				if (dst < ACPM_EXYNOS9610_SRAM_SAFE_MIN ||
				    dst + fw_size > ACPM_EXYNOS9610_SRAM_SIZE) {
					dev_err(acpm->dev,
						"APM plugin[%u]: unsafe dst 0x%x size 0x%zx\n",
						id, dst, fw_size);
					continue;
				}

				__iowrite32_copy(acpm->sram_base + dst,
						 fw_data, fw_size / 4);
				dev_info(acpm->dev,
					 "APM plugin[%u]: loaded %s (%zu bytes) -> 0x%x\n",
					 id, name, fw_size, dst);
				cmd[0] = ACPM_IPC_PROTOCOL_DP_A |
					 ((id & 0x7) << ACPM_IPC_PROTOCOL_ID_SHIFT);
			} else {
				cmd[0] = ACPM_IPC_PROTOCOL_DP_D |
					 ((id & 0x7) << ACPM_IPC_PROTOCOL_ID_SHIFT);
			}

			ret = acpm_do_cmd(&acpm->handle, 4, cmd, ARRAY_SIZE(cmd));
			dev_info(acpm->dev,
				 "APM plugin[%u]: dynamic %s ret=%d rsp=0x%x\n",
				 id, stay_attached ? "attach" : "detach",
				 ret, cmd[0]);
		}
	}
}

static int acpm_probe(struct platform_device *pdev)
{
	const struct acpm_match_data *match_data;
	struct device *dev = &pdev->dev;
	struct device_node *shmem;
	struct acpm_info *acpm;
	resource_size_t size;
	struct resource res;
	int ret;

	acpm = devm_kzalloc(dev, sizeof(*acpm), GFP_KERNEL);
	if (!acpm)
		return -ENOMEM;

	shmem = of_parse_phandle(dev->of_node, "shmem", 0);
	ret = of_address_to_resource(shmem, 0, &res);
	of_node_put(shmem);
	if (ret)
		return dev_err_probe(dev, ret,
				     "Failed to get shared memory.\n");

	size = resource_size(&res);
	acpm->sram_base = devm_ioremap(dev, res.start, size);
	if (!acpm->sram_base)
		return dev_err_probe(dev, -ENOMEM,
				     "Failed to ioremap shared memory.\n");

	match_data = of_device_get_match_data(dev);
	if (!match_data)
		return dev_err_probe(dev, -EINVAL,
				     "Failed to get match data.\n");

	acpm->shmem = acpm->sram_base + match_data->initdata_base;
	acpm->dev = dev;
	acpm->is_exynos9610 =
		match_data->initdata_base == ACPM_EXYNOS9610_INITDATA_BASE;

	if (acpm->is_exynos9610) {
		acpm->timer_base = devm_ioremap(dev,
						ACPM_EXYNOS9610_TIMER_APM_PHYS,
						ACPM_EXYNOS9610_TIMER_APM_SIZE);
		acpm_exynos9610_timer_clear(acpm);
	}

	ret = acpm_channels_init(acpm);
	if (ret)
		return ret;

	acpm_setup_ops(acpm);

	platform_set_drvdata(pdev, acpm);
	WRITE_ONCE(acpm_inst, acpm);

	if (acpm->is_exynos9610) {
		acpm_exynos9610_plugins_init(acpm);
		acpm_exynos9610_drain_logs(acpm, "boot", true);
		INIT_DELAYED_WORK(&acpm->log_work, acpm_exynos9610_log_work);
		schedule_delayed_work(&acpm->log_work, msecs_to_jiffies(500));
	}

	return devm_of_platform_populate(dev);
}

static void acpm_handle_put(struct acpm_handle *handle)
{
	struct acpm_info *acpm = handle_to_acpm_info(handle);
	struct device *dev = acpm->dev;

	module_put(dev->driver->owner);
	put_device(dev);
}

static void devm_acpm_release(struct device *dev, void *res)
{
	acpm_handle_put(*(struct acpm_handle **)res);
}

static struct acpm_handle *acpm_get_by_node(struct device *dev,
					    struct device_node *np)
{
	struct platform_device *pdev;
	struct device_link *link;
	struct acpm_info *acpm;

	pdev = of_find_device_by_node(np);
	if (!pdev)
		return ERR_PTR(-EPROBE_DEFER);

	acpm = platform_get_drvdata(pdev);
	if (!acpm) {
		platform_device_put(pdev);
		return ERR_PTR(-EPROBE_DEFER);
	}

	if (!try_module_get(pdev->dev.driver->owner)) {
		platform_device_put(pdev);
		return ERR_PTR(-EPROBE_DEFER);
	}

	link = device_link_add(dev, &pdev->dev, DL_FLAG_AUTOREMOVE_SUPPLIER);
	if (!link) {
		dev_err(&pdev->dev,
			"Failed to create device link to consumer %s.\n",
			dev_name(dev));
		platform_device_put(pdev);
		module_put(pdev->dev.driver->owner);
		return ERR_PTR(-EINVAL);
	}

	return &acpm->handle;
}

struct acpm_handle *devm_acpm_get_by_node(struct device *dev,
					  struct device_node *np)
{
	struct acpm_handle **ptr, *handle;

	ptr = devres_alloc(devm_acpm_release, sizeof(*ptr), GFP_KERNEL);
	if (!ptr)
		return ERR_PTR(-ENOMEM);

	handle = acpm_get_by_node(dev, np);
	if (!IS_ERR(handle)) {
		*ptr = handle;
		devres_add(dev, ptr);
	} else {
		devres_free(ptr);
	}

	return handle;
}
EXPORT_SYMBOL_GPL(devm_acpm_get_by_node);

static const struct acpm_match_data acpm_gs101 = {
	.initdata_base = ACPM_GS101_INITDATA_BASE,
};

static const struct acpm_match_data acpm_exynos9610 = {
	.initdata_base = ACPM_EXYNOS9610_INITDATA_BASE,
};

static const struct of_device_id acpm_match[] = {
	{
		.compatible = "google,gs101-acpm-ipc",
		.data = &acpm_gs101,
	}, {
		.compatible = "samsung,exynos9610-acpm-ipc",
		.data = &acpm_exynos9610,
	}, {
		.compatible = "samsung,exynos9611-acpm-ipc",
		.data = &acpm_exynos9610,
	},
	{},
};
MODULE_DEVICE_TABLE(of, acpm_match);

static int acpm_suspend(struct device *dev)
{
	struct acpm_info *acpm = dev_get_drvdata(dev);

	if (acpm->is_exynos9610) {
		cancel_delayed_work_sync(&acpm->log_work);
		acpm_exynos9610_drain_logs(acpm, "suspend", true);
	}

	return 0;
}

static int acpm_resume(struct device *dev)
{
	struct acpm_info *acpm = dev_get_drvdata(dev);

	if (acpm->is_exynos9610)
		schedule_delayed_work(&acpm->log_work, msecs_to_jiffies(500));

	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(acpm_pm_ops, acpm_suspend, acpm_resume);

static struct platform_driver acpm_driver = {
	.probe	= acpm_probe,
	.driver	= {
		.name = "exynos-acpm-protocol",
		.of_match_table	= acpm_match,
		.pm = pm_sleep_ptr(&acpm_pm_ops),
	},
};
module_platform_driver(acpm_driver);

MODULE_AUTHOR("Tudor Ambarus <tudor.ambarus@linaro.org>");
MODULE_DESCRIPTION("Samsung Exynos ACPM mailbox protocol driver");
MODULE_LICENSE("GPL");
