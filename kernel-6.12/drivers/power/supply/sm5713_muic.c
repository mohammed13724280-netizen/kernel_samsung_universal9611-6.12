// SPDX-License-Identifier: GPL-2.0-only

#include <linux/bitops.h>
#include <linux/debugfs.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/power_supply.h>
#include <linux/regmap.h>
#include <linux/usb/typec.h>
#include <linux/workqueue.h>

#define SM5713_MUIC_DEVICEID		0x00
#define SM5713_MUIC_CNTL		0x05
#define SM5713_MUIC_DEVICETYPE1		0x07
#define SM5713_MUIC_DEVICETYPE2		0x08
#define SM5713_MUIC_MANUAL_SW		0x06
#define SM5713_MUIC_ADC			0x51

#define SM5713_MUIC_DT1_SDP		BIT(1)
#define SM5713_MUIC_DT1_DCP		BIT(2)
#define SM5713_MUIC_DT1_CDP		BIT(3)
#define SM5713_MUIC_DT1_AFC		BIT(5)
#define SM5713_MUIC_DT1_QC20		BIT(6)

#define SM5713_MUIC_DT2_OTG		BIT(4)

#define SM5713_MUIC_CNTL_MANUAL		BIT(2)
#define SM5713_MUIC_SW_OPEN		0x0
#define SM5713_MUIC_SW_USB		0x9

#define SM5713_MUIC_POLL_PERIOD		msecs_to_jiffies(1000)

struct sm5713_muic {
	struct device *dev;
	struct regmap *regmap;
	struct power_supply *psy;
	struct mutex lock;
	struct delayed_work work;
	struct typec_port *typec_port;
	struct typec_partner *typec_partner;
	bool suspended;
	bool online;
	bool otg;
	int usb_type;
	u32 devtype1;
	u32 devtype2;
	u32 adc;
	u32 cntl;
};

static int sm5713_muic_decode(u32 dt1)
{
	if (dt1 & (SM5713_MUIC_DT1_AFC | SM5713_MUIC_DT1_QC20))
		return POWER_SUPPLY_USB_TYPE_DCP;
	if (dt1 & SM5713_MUIC_DT1_DCP)
		return POWER_SUPPLY_USB_TYPE_DCP;
	if (dt1 & SM5713_MUIC_DT1_CDP)
		return POWER_SUPPLY_USB_TYPE_CDP;
	if (dt1 & SM5713_MUIC_DT1_SDP)
		return POWER_SUPPLY_USB_TYPE_SDP;

	return POWER_SUPPLY_USB_TYPE_UNKNOWN;
}

static void sm5713_muic_poll(struct work_struct *work)
{
	struct sm5713_muic *muic =
		container_of(to_delayed_work(work), struct sm5713_muic, work);
	u32 dt1, dt2;

	mutex_lock(&muic->lock);

	if (!regmap_read(muic->regmap, SM5713_MUIC_DEVICETYPE1, &dt1) &&
	    !regmap_read(muic->regmap, SM5713_MUIC_DEVICETYPE2, &dt2)) {
		bool otg = dt2 & SM5713_MUIC_DT2_OTG;
		int usb_type = sm5713_muic_decode(dt1);
		u32 adc, cntl;

		regmap_read(muic->regmap, SM5713_MUIC_ADC, &adc);
		regmap_read(muic->regmap, SM5713_MUIC_CNTL, &cntl);

		if (otg != muic->otg || usb_type != muic->usb_type) {
			dev_info(muic->dev,
				 "type %d -> %d, otg %d -> %d (DEVICETYPE1 %#04x DEVICETYPE2 %#04x ADC %#04x CNTL %#04x)\n",
				 muic->usb_type, usb_type, muic->otg, otg,
				 dt1, dt2, adc, cntl);

			if (muic->typec_port) {
				bool attached = otg ||
					usb_type != POWER_SUPPLY_USB_TYPE_UNKNOWN;

				typec_set_data_role(muic->typec_port,
						    otg ? TYPEC_HOST : TYPEC_DEVICE);
				typec_set_pwr_role(muic->typec_port,
						   otg ? TYPEC_SOURCE : TYPEC_SINK);

				if (attached && !muic->typec_partner) {
					struct typec_partner_desc desc = { };

					muic->typec_partner =
						typec_register_partner(muic->typec_port,
								       &desc);
					if (IS_ERR(muic->typec_partner))
						muic->typec_partner = NULL;
				} else if (!attached && muic->typec_partner) {
					typec_unregister_partner(muic->typec_partner);
					muic->typec_partner = NULL;
				}
			}
		}

		muic->devtype1 = dt1;
		muic->devtype2 = dt2;
		muic->otg = otg;
		muic->usb_type = usb_type;
		muic->online = usb_type != POWER_SUPPLY_USB_TYPE_UNKNOWN;
		muic->adc = adc;
		muic->cntl = cntl;
	}

	mutex_unlock(&muic->lock);

	if (muic->suspended)
		return;

	schedule_delayed_work(&muic->work, SM5713_MUIC_POLL_PERIOD);
}

static int sm5713_muic_set_otg(struct sm5713_muic *muic, bool on)
{
	int ret;

	mutex_lock(&muic->lock);

	ret = regmap_update_bits(muic->regmap, SM5713_MUIC_MANUAL_SW,
				 GENMASK(5, 0),
				 on ? SM5713_MUIC_SW_USB : SM5713_MUIC_SW_OPEN);
	if (!ret)
		ret = regmap_update_bits(muic->regmap, SM5713_MUIC_CNTL,
					 SM5713_MUIC_CNTL_MANUAL,
					 on ? SM5713_MUIC_CNTL_MANUAL : 0);

	mutex_unlock(&muic->lock);

	dev_info(muic->dev, "otg %s\n", on ? "on" : "off");

	return ret;
}

static ssize_t sm5713_muic_otg_write(struct file *file,
				     const char __user *ubuf,
				     size_t count, loff_t *ppos)
{
	struct seq_file *s = file->private_data;
	struct sm5713_muic *muic = s->private;
	unsigned int value;
	char buf[8];

	if (count == 0 || count >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;
	buf[count] = '\0';

	if (kstrtouint(buf, 0, &value))
		return -EINVAL;

	if (sm5713_muic_set_otg(muic, value))
		return -EIO;

	return count;
}

static int sm5713_muic_otg_show(struct seq_file *s, void *unused)
{
	struct sm5713_muic *muic = s->private;
	u32 manual = 0, cntl = 0;

	mutex_lock(&muic->lock);
	regmap_read(muic->regmap, SM5713_MUIC_MANUAL_SW, &manual);
	regmap_read(muic->regmap, SM5713_MUIC_CNTL, &cntl);
	mutex_unlock(&muic->lock);

	seq_printf(s, "manual=%d switch=%#04x cntl=%#04x devtype1=%#04x devtype2=%#04x adc=%#04x\n",
		   !!(cntl & SM5713_MUIC_CNTL_MANUAL), manual, cntl,
		   muic->devtype1, muic->devtype2, muic->adc);

	return 0;
}
static int sm5713_muic_otg_open(struct inode *inode, struct file *file)
{
	return single_open(file, sm5713_muic_otg_show, inode->i_private);
}

static const struct file_operations sm5713_muic_otg_fops = {
	.owner		= THIS_MODULE,
	.open		= sm5713_muic_otg_open,
	.read		= seq_read,
	.write		= sm5713_muic_otg_write,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static int sm5713_muic_get_property(struct power_supply *psy,
				    enum power_supply_property psp,
				    union power_supply_propval *val)
{
	struct sm5713_muic *muic = power_supply_get_drvdata(psy);

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = muic->online;
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = muic->online;
		break;
	case POWER_SUPPLY_PROP_USB_TYPE:
		val->intval = muic->usb_type;
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static int sm5713_muic_property_is_writeable(struct power_supply *psy,
					     enum power_supply_property psp)
{
	return 0;
}

static enum power_supply_property sm5713_muic_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_USB_TYPE,
};

static const struct power_supply_desc sm5713_muic_desc = {
	.name		= "sm5713-muic",
	.type		= POWER_SUPPLY_TYPE_USB,
	.properties	= sm5713_muic_props,
	.num_properties	= ARRAY_SIZE(sm5713_muic_props),
	.get_property	= sm5713_muic_get_property,
	.property_is_writeable = sm5713_muic_property_is_writeable,
	.usb_types	= BIT(POWER_SUPPLY_USB_TYPE_SDP) |
			  BIT(POWER_SUPPLY_USB_TYPE_DCP) |
			  BIT(POWER_SUPPLY_USB_TYPE_CDP),
};

static const struct regmap_config sm5713_muic_regmap_config = {
	.reg_bits	= 8,
	.val_bits	= 8,
	.max_register	= SM5713_MUIC_ADC,
};

static int sm5713_muic_probe(struct i2c_client *client)
{
	struct power_supply_config psy_cfg = {};
	struct sm5713_muic *muic;
	u32 id;
	int ret;

	muic = devm_kzalloc(&client->dev, sizeof(*muic), GFP_KERNEL);
	if (!muic)
		return -ENOMEM;

	muic->dev = &client->dev;
	mutex_init(&muic->lock);
	INIT_DELAYED_WORK(&muic->work, sm5713_muic_poll);

	muic->regmap = devm_regmap_init_i2c(client,
					    &sm5713_muic_regmap_config);
	if (IS_ERR(muic->regmap))
		return dev_err_probe(&client->dev, PTR_ERR(muic->regmap),
				     "Failed to init register map\n");

	ret = regmap_read(muic->regmap, SM5713_MUIC_DEVICEID, &id);
	if (ret)
		return dev_err_probe(&client->dev, ret,
				     "Failed to read device ID\n");

	dev_info(&client->dev, "SM5713 MUIC, device ID %#04x\n", id);

	psy_cfg.drv_data = muic;
	psy_cfg.fwnode = dev_fwnode(&client->dev);
	muic->psy = devm_power_supply_register(&client->dev, &sm5713_muic_desc,
					       &psy_cfg);
	if (IS_ERR(muic->psy))
		return dev_err_probe(&client->dev, PTR_ERR(muic->psy),
				     "Failed to register power supply\n");

	struct typec_capability typec_cap = {
		.type = TYPEC_PORT_DRP,
		.data = TYPEC_PORT_DRD,
		.revision = 0x0120,
		.prefer_role = TYPEC_SINK,
	};

	muic->typec_port = typec_register_port(&client->dev, &typec_cap);
	if (IS_ERR(muic->typec_port)) {
		dev_warn(&client->dev, "Failed to register Type-C port: %ld\n",
			 PTR_ERR(muic->typec_port));
		muic->typec_port = NULL;
	}

	i2c_set_clientdata(client, muic);

	debugfs_create_file("otg", 0644, NULL, muic, &sm5713_muic_otg_fops);

	sm5713_muic_poll(&muic->work.work);
	schedule_delayed_work(&muic->work, SM5713_MUIC_POLL_PERIOD);

	return 0;
}

static int sm5713_muic_suspend(struct device *dev)
{
	struct sm5713_muic *muic = dev_get_drvdata(dev);

	muic->suspended = true;
	cancel_delayed_work_sync(&muic->work);
	return 0;
}

static int sm5713_muic_resume(struct device *dev)
{
	struct sm5713_muic *muic = dev_get_drvdata(dev);

	muic->suspended = false;
	schedule_delayed_work(&muic->work, 0);
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(sm5713_muic_pm_ops, sm5713_muic_suspend,
				sm5713_muic_resume);

static void sm5713_muic_remove(struct i2c_client *client)
{
	struct sm5713_muic *muic = i2c_get_clientdata(client);

	cancel_delayed_work_sync(&muic->work);
	if (muic->typec_partner)
		typec_unregister_partner(muic->typec_partner);
	if (muic->typec_port)
		typec_unregister_port(muic->typec_port);
}

static const struct of_device_id sm5713_muic_of_match[] = {
	{ .compatible = "samsung,sm5713-muic" },
	{ }
};
MODULE_DEVICE_TABLE(of, sm5713_muic_of_match);

static const struct i2c_device_id sm5713_muic_i2c_id[] = {
	{ "sm5713-muic" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, sm5713_muic_i2c_id);

static struct i2c_driver sm5713_muic_driver = {
	.driver = {
		.name = "sm5713-muic",
		.pm = pm_ptr(&sm5713_muic_pm_ops),
		.of_match_table = sm5713_muic_of_match,
	},
	.probe = sm5713_muic_probe,
	.remove = sm5713_muic_remove,
	.id_table = sm5713_muic_i2c_id,
};
module_i2c_driver(sm5713_muic_driver);

MODULE_DESCRIPTION("Silicon Mitus SM5713 MUIC driver");
MODULE_LICENSE("GPL");
