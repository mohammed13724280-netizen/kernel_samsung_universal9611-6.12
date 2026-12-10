// SPDX-License-Identifier: GPL-2.0-only

#include <linux/debugfs.h>
#include <linux/firmware/samsung/exynos-acpm-protocol.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <soc/samsung/exynos_acpm_dvfs.h>

#define ACPM_DVFS_FREQ_REQ	0
#define ACPM_DVFS_FREQ_GET	1
#define ACPM_DVFS_SET_INIT_FREQ	3
#define ACPM_DVFS_DATA_INIT	5

#define ACPM_DVFS_CPUCL0	2
#define ACPM_DVFS_CPUCL1	3

static const u32 acpm_dvfs_probe_ids[] = {
	0x4002, 0x4003,
	2, 3,
};

struct acpm_dvfs {
	struct device *dev;
	struct acpm_handle *acpm;
	unsigned int chan;
	struct dentry *debugfs;
	enum acpm_front_mode front_mode;
};

static int acpm_dvfs_send(struct acpm_dvfs *dvfs, unsigned int id, u32 cmd,
			  unsigned long rate, u32 arg, u32 *result)
{
	u32 msg[4] = { id, rate, cmd, arg };
	int ret;

	ret = acpm_do_cmd(dvfs->acpm, dvfs->chan, msg, ARRAY_SIZE(msg));
	if (ret)
		return ret;

	if (result)
		*result = msg[1];

	return 0;
}

static int acpm_dvfs_send_nowait(struct acpm_dvfs *dvfs, u32 *msg)
{
	struct acpm_xfer xfer = {
		.txd = msg,
		.rxd = msg,
		.txlen = 4 * sizeof(u32),
		.rxlen = 4 * sizeof(u32),
		.acpm_chan_id = dvfs->chan,
		.no_wait = true,
		.front_mode = dvfs->front_mode,
	};

	return acpm_do_xfer(dvfs->acpm, &xfer);
}

static int acpm_dvfs_get_rate(struct acpm_dvfs *dvfs, unsigned int id,
			      unsigned long *rate)
{
	u32 value;
	int ret;

	ret = acpm_dvfs_send(dvfs, id, ACPM_DVFS_FREQ_GET, 0, 0, &value);
	if (ret)
		return ret;

	*rate = value;

	return 0;
}

#define ACPM_DVFS_CPUCL1_MAX	2300000UL
#define ACPM_DVFS_CPUCL0_MAX	1700000UL
#define ACPM_DVFS_MIF_MAX	2093000UL
#define ACPM_DVFS_INT_MAX	667000UL
#define ACPM_DVFS_INTCAM_MAX	690000UL
#define ACPM_DVFS_CAM_MAX	700000UL
#define ACPM_DVFS_DISP_MAX	533000UL
#define ACPM_DVFS_AUD_MAX	1180000UL

static struct acpm_dvfs *acpm_dvfs_inst;

static int acpm_dvfs_set_rate(struct acpm_dvfs *dvfs, unsigned int id,
			      unsigned long rate)
{
	u32 max, msg[4];

	switch (id) {
	case 0:
	case 0x4000:
		max = ACPM_DVFS_MIF_MAX;
		break;
	case 1:
	case 0x4001:
		max = ACPM_DVFS_INT_MAX;
		break;
	case 2:
	case 0x4002:
		max = ACPM_DVFS_CPUCL0_MAX;
		break;
	case 3:
	case 0x4003:
		max = ACPM_DVFS_CPUCL1_MAX;
		break;
	case 5:
	case 0x4005:
		max = ACPM_DVFS_INTCAM_MAX;
		break;
	case 6:
	case 0x4006:
		max = ACPM_DVFS_CAM_MAX;
		break;
	case 7:
	case 0x4007:
		max = ACPM_DVFS_DISP_MAX;
		break;
	case 8:
	case 0x4008:
		max = ACPM_DVFS_AUD_MAX;
		break;
	default:
		return -EINVAL;
	}

	if (rate > max)
		rate = max;

	msg[0] = id;
	msg[1] = rate;
	msg[2] = ACPM_DVFS_FREQ_REQ;
	msg[3] = 0;

	return acpm_do_cmd(dvfs->acpm, dvfs->chan, msg, ARRAY_SIZE(msg));
}

int exynos_acpm_dvfs_set_rate(unsigned int id, unsigned long rate_khz)
{
	struct acpm_dvfs *dvfs = READ_ONCE(acpm_dvfs_inst);

	if (!dvfs)
		return -EPROBE_DEFER;

	return acpm_dvfs_set_rate(dvfs, id, rate_khz);
}
EXPORT_SYMBOL_GPL(exynos_acpm_dvfs_set_rate);

int exynos_acpm_dvfs_set_init_freq(unsigned int id, unsigned long rate_khz)
{
	struct acpm_dvfs *dvfs = READ_ONCE(acpm_dvfs_inst);
	u32 msg[4] = { id, rate_khz, ACPM_DVFS_DATA_INIT,
		       ACPM_DVFS_SET_INIT_FREQ };

	if (!dvfs)
		return -EPROBE_DEFER;

	return acpm_do_cmd(dvfs->acpm, dvfs->chan, msg, ARRAY_SIZE(msg));
}
EXPORT_SYMBOL_GPL(exynos_acpm_dvfs_set_init_freq);

int exynos_acpm_dvfs_set_release(unsigned int id, bool active)
{
	struct acpm_dvfs *dvfs = READ_ONCE(acpm_dvfs_inst);
	u32 msg[4] = { id, active ? 1 : 0, ACPM_DVFS_DATA_INIT, 2 };

	if (!dvfs)
		return -EPROBE_DEFER;

	return acpm_do_cmd(dvfs->acpm, dvfs->chan, msg, ARRAY_SIZE(msg));
}
EXPORT_SYMBOL_GPL(exynos_acpm_dvfs_set_release);

int exynos_acpm_dvfs_get_rate(unsigned int id, unsigned long *rate_khz)
{
	struct acpm_dvfs *dvfs = READ_ONCE(acpm_dvfs_inst);

	if (!dvfs)
		return -EPROBE_DEFER;

	return acpm_dvfs_get_rate(dvfs, id, rate_khz);
}
EXPORT_SYMBOL_GPL(exynos_acpm_dvfs_get_rate);

static int acpm_dvfs_dump_show(struct seq_file *s, void *unused)
{
	struct acpm_dvfs *dvfs = s->private;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(acpm_dvfs_probe_ids); i++) {
		unsigned long rate;
		u32 id = acpm_dvfs_probe_ids[i];
		int ret;

		ret = acpm_dvfs_get_rate(dvfs, id, &rate);
		if (ret)
			seq_printf(s, "id 0x%04x: error %d\n", id, ret);
		else
			seq_printf(s, "id 0x%04x: %lu Hz\n", id, rate);
	}

	return 0;
}
DEFINE_SHOW_ATTRIBUTE(acpm_dvfs_dump);

static ssize_t acpm_dvfs_set_write(struct file *file, const char __user *ubuf,
				   size_t count, loff_t *ppos)
{
	struct acpm_dvfs *dvfs = file->private_data;
	unsigned int id, cmd = ACPM_DVFS_FREQ_REQ, arg = 0;
	unsigned long rate;
	u32 msg[4];
	char buf[40];
	int ret;

	if (count == 0 || count >= sizeof(buf))
		return -EINVAL;

	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;

	buf[count] = '\0';
	if (sscanf(buf, "%u %lu %u %u", &id, &rate, &cmd, &arg) < 2)
		return -EINVAL;

	if (cmd == ACPM_DVFS_FREQ_REQ && !arg) {
		ret = acpm_dvfs_set_rate(dvfs, id, rate);
	} else {
		msg[0] = id;
		msg[1] = rate;
		msg[2] = cmd;
		msg[3] = arg;
		ret = acpm_dvfs_send_nowait(dvfs, msg);
	}
	if (ret)
		return ret;

	dev_info(dvfs->dev, "posted cmd %u id %#x rate %lu arg %u\n", cmd, id,
		 rate, arg);
	*ppos += count;

	return count;
}

static int acpm_dvfs_mode_show(struct seq_file *s, void *unused)
{
	struct acpm_dvfs *dvfs = s->private;

	seq_printf(s, "%d\n", dvfs->front_mode);
	return 0;
}
static ssize_t acpm_dvfs_mode_write(struct file *file, const char __user *ubuf,
				    size_t count, loff_t *ppos)
{
	struct seq_file *s = file->private_data;
	struct acpm_dvfs *dvfs = s->private;
	unsigned int mode;
	char buf[8];

	if (count == 0 || count >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;
	buf[count] = '\0';
	if (kstrtouint(buf, 0, &mode) || mode > ACPM_FRONT_VENDOR)
		return -EINVAL;

	dvfs->front_mode = mode;
	dev_info(dvfs->dev, "front mode %u\n", mode);

	return count;
}
static int acpm_dvfs_mode_open(struct inode *inode, struct file *file)
{
	return single_open(file, acpm_dvfs_mode_show, inode->i_private);
}
static const struct file_operations acpm_dvfs_mode_fops = {
	.owner = THIS_MODULE,
	.open = acpm_dvfs_mode_open,
	.read = seq_read,
	.write = acpm_dvfs_mode_write,
	.llseek = seq_lseek,
	.release = single_release,
};

static const struct file_operations acpm_dvfs_set_fops = {
	.open = simple_open,
	.write = acpm_dvfs_set_write,
	.llseek = noop_llseek,
};

static int acpm_dvfs_probe(struct platform_device *pdev)
{
	struct acpm_dvfs *dvfs;
	struct device *dev = &pdev->dev;
	u32 chan;
	int ret;

	ret = of_property_read_u32(dev->of_node, "acpm-ipc-channel", &chan);
	if (ret)
		return dev_err_probe(dev, ret, "missing acpm-ipc-channel\n");

	dvfs = devm_kzalloc(dev, sizeof(*dvfs), GFP_KERNEL);
	if (!dvfs)
		return -ENOMEM;

	dvfs->dev = dev;
	dvfs->chan = chan;
	dvfs->acpm = devm_acpm_get_by_node(dev, dev->parent->of_node);
	if (IS_ERR(dvfs->acpm))
		return dev_err_probe(dev, PTR_ERR(dvfs->acpm),
				     "failed to get ACPM handle\n");

	platform_set_drvdata(pdev, dvfs);
	WRITE_ONCE(acpm_dvfs_inst, dvfs);

	dvfs->debugfs = debugfs_create_dir("acpm-dvfs", NULL);
	debugfs_create_file("dump", 0444, dvfs->debugfs, dvfs,
			    &acpm_dvfs_dump_fops);
	debugfs_create_file("mode", 0644, dvfs->debugfs, dvfs,
			    &acpm_dvfs_mode_fops);
	debugfs_create_file("set", 0200, dvfs->debugfs, dvfs,
			    &acpm_dvfs_set_fops);

	dev_info(dev, "ACPM DVFS channel %u\n", dvfs->chan);

	return 0;
}

static void acpm_dvfs_remove(struct platform_device *pdev)
{
	struct acpm_dvfs *dvfs = platform_get_drvdata(pdev);

	WRITE_ONCE(acpm_dvfs_inst, NULL);
	debugfs_remove_recursive(dvfs->debugfs);
}

static const struct of_device_id acpm_dvfs_of_match[] = {
	{ .compatible = "samsung,exynos-acpm-dvfs" },
	{  }
};
MODULE_DEVICE_TABLE(of, acpm_dvfs_of_match);

static struct platform_driver acpm_dvfs_driver = {
	.probe = acpm_dvfs_probe,
	.remove = acpm_dvfs_remove,
	.driver = {
		.name = "exynos-acpm-dvfs",
		.of_match_table = acpm_dvfs_of_match,
	},
};
module_platform_driver(acpm_dvfs_driver);

MODULE_AUTHOR("Bao Anh <baoanh@example.com>");
MODULE_DESCRIPTION("Exynos ACPM DVFS client");
MODULE_LICENSE("GPL");
