// SPDX-License-Identifier: GPL-2.0-only
/*
 * leds-sm5713-fled.c - Silicon Mitus SM5713 Flash LED driver
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/mfd/sm5713.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#define MAX_TORCH_LEVELS_5713	5

enum {
	FLED_MODE_OFF		= 0x0,
	FLED_MODE_TORCH		= 0x1,
	FLED_MODE_FLASH		= 0x2,
	FLED_MODE_EXTERNAL	= 0x3,
};

struct sm5713_fled_led {
	int fen_pin;
	int men_pin;
	u8 flash_brightness;
	u8 preflash_brightness;
	u8 torch_brightness;
	u8 timeout;
	u32 torch_brightness_levels[MAX_TORCH_LEVELS_5713];
	bool apply_torch_brightness_control;
	bool en_mled;
	bool en_fled;
	bool used_gpio_ctrl;
	u32 sysfs_input_data;
};

struct sm5713_fled_data {
	struct device *dev;
	struct device *rear_fled_dev;
	struct mutex fled_mutex;
	struct sm5713_fled_led led[SM5713_FLED_MAX_NUM];
	int torch_on_cnt;
	int flash_on_cnt;
};

static struct sm5713_fled_data *g_sm5713_fled;
extern struct class *camera_class;

static void fled_set_mode(u8 fled_index, u8 mode)
{
	switch (fled_index) {
	case SM5713_FLED_INDEX_1:
	case SM5713_FLED_INDEX_2:
		sm5713_chg_regmap_update(SM5713_CHG_REG_FLED1CNTL1 + (fled_index * 2),
					 mode, 0x03);
		break;
	case SM5713_FLED_INDEX_3:
		sm5713_chg_regmap_update(SM5713_CHG_REG_FLED3CNTL,
					 mode << 4, 0x10);
		break;
	}
}

static void fled_set_fled_current(u8 fled_index, u8 offset)
{
	if (fled_index == SM5713_FLED_INDEX_1 || fled_index == SM5713_FLED_INDEX_2)
		sm5713_chg_regmap_update(SM5713_CHG_REG_FLED1CNTL2 + (fled_index * 2),
					 offset, 0x0f);
}

static void fled_set_mled_current(u8 fled_index, u8 offset)
{
	switch (fled_index) {
	case SM5713_FLED_INDEX_1:
	case SM5713_FLED_INDEX_2:
		sm5713_chg_regmap_update(SM5713_CHG_REG_FLED1CNTL2 + (fled_index * 2),
					 offset << 4, 0x70);
		break;
	case SM5713_FLED_INDEX_3:
		sm5713_chg_regmap_update(SM5713_CHG_REG_FLED3CNTL,
					 offset, 0x0f);
		break;
	}
}

static int sm5713_fled_control(u8 fled_index, u8 fled_mode)
{
	struct sm5713_fled_data *fled = g_sm5713_fled;
	struct sm5713_fled_led *led;

	if (!fled || fled_index >= SM5713_FLED_MAX_NUM)
		return -ENXIO;

	led = &fled->led[fled_index];

	if (fled_mode == FLED_MODE_FLASH) {
		if (gpio_is_valid(led->fen_pin) &&
		    gpio_request(led->fen_pin, "sm5713_fled") == 0) {
			gpio_direction_output(led->fen_pin, 0);
			msleep(10);
			fled_set_mode(fled_index, FLED_MODE_EXTERNAL);
			gpio_set_value(led->fen_pin, 1);
			if (gpio_is_valid(led->men_pin) &&
			    gpio_request(led->men_pin, "sm5713_mled") == 0)
				gpio_direction_output(led->men_pin, 0);
			led->used_gpio_ctrl = true;
		} else {
			fled_set_mode(fled_index, FLED_MODE_FLASH);
			led->used_gpio_ctrl = false;
		}
	} else if (fled_mode == FLED_MODE_TORCH) {
		if (gpio_is_valid(led->men_pin) &&
		    gpio_request(led->men_pin, "sm5713_mled") == 0) {
			gpio_direction_output(led->men_pin, 0);
			fled_set_mode(fled_index, FLED_MODE_EXTERNAL);
			gpio_set_value(led->men_pin, 1);
			if (gpio_is_valid(led->fen_pin) &&
			    gpio_request(led->fen_pin, "sm5713_fled") == 0)
				gpio_direction_output(led->fen_pin, 0);
			led->used_gpio_ctrl = true;
		} else {
			fled_set_mode(fled_index, FLED_MODE_TORCH);
			led->used_gpio_ctrl = false;
		}
	} else if (fled_mode == FLED_MODE_OFF) {
		fled_set_mode(fled_index, FLED_MODE_OFF);
		if (led->used_gpio_ctrl) {
			if (gpio_is_valid(led->fen_pin)) {
				gpio_set_value(led->fen_pin, 0);
				gpio_free(led->fen_pin);
			}
			if (gpio_is_valid(led->men_pin)) {
				gpio_set_value(led->men_pin, 0);
				gpio_free(led->men_pin);
			}
			led->used_gpio_ctrl = false;
		}
		if (led->en_mled) {
			fled->torch_on_cnt--;
			if (fled->torch_on_cnt == 0 && fled->flash_on_cnt == 0)
				sm5713_chg_set_fled_boost(false);
			led->en_mled = false;
		}
		if (led->en_fled) {
			fled->flash_on_cnt--;
			if (fled->flash_on_cnt == 0 && fled->torch_on_cnt == 0)
				sm5713_chg_set_fled_boost(false);
			led->en_fled = false;
		}
	} else {
		return -EINVAL;
	}

	return 0;
}

static int sm5713_fled_torch_on(u8 fled_index, u8 brightness)
{
	struct sm5713_fled_data *fled = g_sm5713_fled;
	struct sm5713_fled_led *led;

	if (!fled || fled_index >= SM5713_FLED_MAX_NUM)
		return -ENXIO;

	led = &fled->led[fled_index];

	mutex_lock(&fled->fled_mutex);
	fled_set_mled_current(fled_index,
			      brightness ? brightness : led->torch_brightness);
	if (!led->en_mled) {
		if (fled->torch_on_cnt == 0 && fled->flash_on_cnt == 0)
			sm5713_chg_set_fled_boost(true);
		led->en_mled = true;
		fled->torch_on_cnt++;
	}
	sm5713_fled_control(fled_index, FLED_MODE_TORCH);
	mutex_unlock(&fled->fled_mutex);

	return 0;
}

static int sm5713_fled_flash_on(u8 fled_index, u8 brightness)
{
	struct sm5713_fled_data *fled = g_sm5713_fled;
	struct sm5713_fled_led *led;

	if (!fled || fled_index >= SM5713_FLED_MAX_NUM)
		return -ENXIO;

	led = &fled->led[fled_index];

	mutex_lock(&fled->fled_mutex);
	fled_set_fled_current(fled_index,
			      brightness ? brightness : led->flash_brightness);
	if (!led->en_fled) {
		if (fled->flash_on_cnt == 0 && fled->torch_on_cnt == 0)
			sm5713_chg_set_fled_boost(true);
		led->en_fled = true;
		fled->flash_on_cnt++;
	}
	sm5713_fled_control(fled_index, FLED_MODE_FLASH);
	mutex_unlock(&fled->fled_mutex);

	return 0;
}

int32_t sm5713_fled_mode_ctrl(u8 fled_index, int state)
{
	struct sm5713_fled_data *fled = g_sm5713_fled;

	if (!fled || fled_index >= SM5713_FLED_MAX_NUM)
		return -EFAULT;

	switch (state) {
	case SM5713_FLED_MODE_MAIN_FLASH:
		return sm5713_fled_flash_on(fled_index,
					    fled->led[fled_index].flash_brightness);
	case SM5713_FLED_MODE_TORCH_FLASH:
		return sm5713_fled_torch_on(fled_index,
					    fled->led[fled_index].torch_brightness);
	case SM5713_FLED_MODE_PRE_FLASH:
		return sm5713_fled_torch_on(fled_index,
					    fled->led[fled_index].preflash_brightness);
	case SM5713_FLED_MODE_PREPARE_FLASH:
	case SM5713_FLED_MODE_CLOSE_FLASH:
		return 0;
	case SM5713_FLED_MODE_OFF:
	default:
		mutex_lock(&fled->fled_mutex);
		sm5713_fled_control(fled_index, FLED_MODE_OFF);
		mutex_unlock(&fled->fled_mutex);
		return 0;
	}
}
EXPORT_SYMBOL_GPL(sm5713_fled_mode_ctrl);

static int get_brightness_index(int store_value)
{
	if (store_value <= 1001)
		return 0;
	if (store_value <= 1002)
		return 1;
	if (store_value <= 1004)
		return 2;
	if (store_value <= 1006)
		return 3;
	return 4;
}

static ssize_t rear_flash_store(struct device *dev, struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct sm5713_fled_data *fled = g_sm5713_fled;
	struct sm5713_fled_led *led;
	u32 val;

	if (!fled)
		return -ENODEV;

	if (kstrtouint(buf, 10, &val))
		return -EINVAL;

	led = &fled->led[SM5713_FLED_INDEX_1];
	mutex_lock(&fled->fled_mutex);

	if (val == 0) {
		led->sysfs_input_data = 0;
		if (led->en_mled || led->en_fled)
			sm5713_fled_control(SM5713_FLED_INDEX_1, FLED_MODE_OFF);
	} else if (val == 200) {
		fled_set_fled_current(SM5713_FLED_INDEX_1, 0x0);
		if (!led->en_fled) {
			if (fled->flash_on_cnt == 0 && fled->torch_on_cnt == 0)
				sm5713_chg_set_fled_boost(true);
			led->en_fled = true;
			fled->flash_on_cnt++;
		}
		sm5713_fled_control(SM5713_FLED_INDEX_1, FLED_MODE_FLASH);
		led->sysfs_input_data = val;
	} else {
		if (val == 1) {
			fled_set_mled_current(SM5713_FLED_INDEX_1, 0x1);
		} else if (val == 100) {
			fled_set_mled_current(SM5713_FLED_INDEX_1, 0x7);
		} else if (val >= 1001 && val <= 1010) {
			if (led->apply_torch_brightness_control) {
				int idx = get_brightness_index(val);

				fled_set_mled_current(SM5713_FLED_INDEX_1,
						      led->torch_brightness_levels[idx]);
			} else {
				u8 cur = (val - 1001 > 7) ? 0x7 : (val - 1001);

				fled_set_mled_current(SM5713_FLED_INDEX_1, cur);
			}
		} else {
			mutex_unlock(&fled->fled_mutex);
			return -EINVAL;
		}

		led->sysfs_input_data = val;
		if (!led->en_mled) {
			if (fled->torch_on_cnt == 0 && fled->flash_on_cnt == 0)
				sm5713_chg_set_fled_boost(true);
			sm5713_fled_control(SM5713_FLED_INDEX_1, FLED_MODE_TORCH);
			led->en_mled = true;
			fled->torch_on_cnt++;
		}
	}

	mutex_unlock(&fled->fled_mutex);
	return count;
}

static ssize_t rear_flash_show(struct device *dev, struct device_attribute *attr,
			       char *buf)
{
	if (!g_sm5713_fled)
		return -ENODEV;

	return sysfs_emit(buf, "%u\n",
			  g_sm5713_fled->led[SM5713_FLED_INDEX_1].sysfs_input_data);
}

static DEVICE_ATTR_RW(rear_flash);

static int sm5713_fled_parse_dt(struct device *dev, struct sm5713_fled_data *fled)
{
	struct device_node *c_np;
	u32 temp, id;
	int ret;

	for_each_child_of_node(dev->of_node, c_np) {
		if (of_property_read_u32(c_np, "id", &id) || id >= SM5713_FLED_MAX_NUM)
			continue;

		if (of_property_read_u32(c_np, "flash-brightness", &temp) == 0)
			fled->led[id].flash_brightness = temp & 0xff;
		if (of_property_read_u32(c_np, "preflash-brightness", &temp) == 0)
			fled->led[id].preflash_brightness = temp & 0xff;
		if (of_property_read_u32(c_np, "torch-brightness", &temp) == 0)
			fled->led[id].torch_brightness = temp & 0xff;
		if (of_property_read_u32(c_np, "timeout", &temp) == 0)
			fled->led[id].timeout = temp & 0xff;

		ret = of_property_read_u32_array(c_np, "torch-brightness-levels",
						 fled->led[id].torch_brightness_levels,
						 MAX_TORCH_LEVELS_5713);
		fled->led[id].apply_torch_brightness_control = (ret == 0);

		fled->led[id].fen_pin = of_get_named_gpio(c_np, "flash-en-gpios", 0);
		fled->led[id].men_pin = of_get_named_gpio(c_np, "torch-en-gpios", 0);
	}

	return 0;
}

static int sm5713_fled_probe(struct platform_device *pdev)
{
	struct sm5713_fled_data *fled;
	int ret, i;

	if (IS_ERR_OR_NULL(camera_class))
		return -EPROBE_DEFER;

	/* Wait until sm5713_charger has initialized its regmap */
	ret = sm5713_chg_regmap_update(SM5713_CHG_REG_FLED1CNTL1, 0, 0x03);
	if (ret == -EPROBE_DEFER)
		return -EPROBE_DEFER;

	fled = devm_kzalloc(&pdev->dev, sizeof(*fled), GFP_KERNEL);
	if (!fled)
		return -ENOMEM;

	fled->dev = &pdev->dev;
	mutex_init(&fled->fled_mutex);

	for (i = 0; i < SM5713_FLED_MAX_NUM; i++) {
		fled->led[i].fen_pin = -EINVAL;
		fled->led[i].men_pin = -EINVAL;
	}

	sm5713_fled_parse_dt(&pdev->dev, fled);

	for (i = 0; i < SM5713_FLED_MAX_NUM; i++)
		fled_set_mode(i, FLED_MODE_OFF);

	fled->rear_fled_dev = device_create(camera_class, &pdev->dev, 0,
					    NULL, "flash");
	if (IS_ERR(fled->rear_fled_dev))
		return PTR_ERR(fled->rear_fled_dev);

	ret = device_create_file(fled->rear_fled_dev, &dev_attr_rear_flash);
	if (ret) {
		device_destroy(camera_class, fled->rear_fled_dev->devt);
		return ret;
	}

	g_sm5713_fled = fled;
	platform_set_drvdata(pdev, fled);
	dev_info(&pdev->dev, "SM5713 flash LED probed\n");
	return 0;
}

static void sm5713_fled_remove(struct platform_device *pdev)
{
	struct sm5713_fled_data *fled = platform_get_drvdata(pdev);

	g_sm5713_fled = NULL;
	if (fled && fled->rear_fled_dev) {
		device_remove_file(fled->rear_fled_dev, &dev_attr_rear_flash);
		device_destroy(camera_class, fled->rear_fled_dev->devt);
	}
}

static const struct of_device_id sm5713_fled_of_match[] = {
	{ .compatible = "siliconmitus,sm5713-fled" },
	{ }
};
MODULE_DEVICE_TABLE(of, sm5713_fled_of_match);

static struct platform_driver sm5713_fled_driver = {
	.driver = {
		.name = "sm5713-fled",
		.of_match_table = sm5713_fled_of_match,
	},
	.probe = sm5713_fled_probe,
	.remove = sm5713_fled_remove,
};
module_platform_driver(sm5713_fled_driver);

MODULE_DESCRIPTION("Silicon Mitus SM5713 Flash LED driver");
MODULE_LICENSE("GPL");
