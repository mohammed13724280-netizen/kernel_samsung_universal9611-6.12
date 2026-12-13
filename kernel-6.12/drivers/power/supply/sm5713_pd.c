// SPDX-License-Identifier: GPL-2.0-only

#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/power_supply.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/unaligned.h>
#include <linux/usb/role.h>
#include <linux/usb/typec.h>

extern void sm5713_muic_set_host_path(bool on);

#define SM5713_PD_REG_INT1		0x01
#define SM5713_PD_REG_INT_MASK1		0x06
#define SM5713_PD_REG_STATUS1		0x0B
#define SM5713_PD_REG_CORR_CNTL4	0x23
#define SM5713_PD_REG_CORR_CNTL5	0x24
#define SM5713_PD_REG_CC_STATUS		0x28
#define SM5713_PD_REG_CC_CNTL1		0x29
#define SM5713_PD_REG_CC_CNTL2		0x2A
#define SM5713_PD_REG_PD_CNTL1		0x38
#define SM5713_PD_REG_PD_CNTL2		0x39
#define SM5713_PD_REG_PD_CNTL4		0x3B
#define SM5713_PD_REG_RX_HEADER_00	0x40
#define SM5713_PD_REG_RX_PAYLOAD_00	0x42
#define SM5713_PD_REG_RX_SRC		0x5E
#define SM5713_PD_REG_RX_BUF_ST		0x5F
#define SM5713_PD_REG_TX_HEADER_00	0x60
#define SM5713_PD_REG_TX_PAYLOAD_00	0x62
#define SM5713_PD_REG_TX_REQ		0x7E
#define SM5713_PD_REG_PD_STATE3		0xD8

#define SM5713_INT1_VBUSPOK		BIT(0)
#define SM5713_INT1_VBUSUVLO		BIT(1)
#define SM5713_INT1_ATTACH		BIT(3)
#define SM5713_INT1_DETACH		BIT(4)

#define SM5713_INT4_RX_DONE		BIT(0)
#define SM5713_INT4_TX_DONE		BIT(1)
#define SM5713_INT4_TX_SOP_ERR		BIT(2)
#define SM5713_INT4_TX_NSOP_ERR		BIT(3)
#define SM5713_INT4_PRL_RST_DONE	BIT(4)
#define SM5713_INT4_HRST_RCVED		BIT(5)
#define SM5713_INT4_HCRST_DONE		BIT(6)
#define SM5713_INT4_TX_DISCARD		BIT(7)

#define SM5713_CC_ATTACH_MASK		0x07
#define SM5713_CC_ATTACH_SOURCE		0x01
#define SM5713_CC_ATTACH_SINK		0x02

#define SM5713_RX_BUF_EMPTY		BIT(2)
#define SM5713_TX_SOP_REQ		0x01

#define PD_CTRL_ACCEPT			0x03
#define PD_CTRL_REJECT			0x04
#define PD_CTRL_PS_RDY			0x06
#define PD_CTRL_GET_SOURCE_CAP		0x07
#define PD_CTRL_DR_SWAP			0x09
#define PD_CTRL_PR_SWAP			0x0A
#define PD_CTRL_WAIT			0x0C
#define PD_CTRL_SOFT_RESET		0x0D

#define PD_DATA_SOURCE_CAP		0x01
#define PD_DATA_REQUEST			0x02

#define PD_SRC_PDO_5V_900MA		(BIT(29) | BIT(26) | (100 << 10) | 90)

#define PD_MAX_OBJS			7
#define PD_MAX_SINK_MV			9000
#define PD_MAX_SINK_MA			2000

struct sm5713_pd {
	struct device *dev;
	struct regmap *regmap;
	struct power_supply *psy;
	struct regulator *vbus;
	struct usb_role_switch *role_sw;
	struct typec_port *typec_port;
	struct typec_partner *typec_partner;
	struct mutex lock;
	struct completion dr_swap_done;

	bool attached;
	bool pd_active;
	bool vbus_on;
	bool dr_swap_pending;
	int dr_swap_result;
	int stored_msg_id;
	enum typec_role pwr_role;
	enum typec_data_role data_role;

	unsigned int req_pos;
	unsigned int req_mv;
	unsigned int req_ma;
	unsigned int cur_mv;
	unsigned int cur_ma;
};

static const struct regmap_config sm5713_pd_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = 0xFF,
};

static int sm5713_pd_tx_msg(struct sm5713_pd *pd, u8 msg_type,
			    const u32 *objs, unsigned int num_objs)
{
	u8 hdr_buf[2];
	u8 pay_buf[PD_MAX_OBJS * 4];
	u16 hdr;
	unsigned int i;
	int ret;

	hdr = (msg_type & 0x1F) |
	      (pd->data_role == TYPEC_HOST ? BIT(5) : 0) |
	      (1 << 6) |
	      (pd->pwr_role == TYPEC_SOURCE ? BIT(8) : 0) |
	      ((num_objs & 0x7) << 12);
	put_unaligned_le16(hdr, hdr_buf);

	ret = regmap_bulk_write(pd->regmap, SM5713_PD_REG_TX_HEADER_00,
				hdr_buf, sizeof(hdr_buf));
	if (ret)
		return ret;

	if (num_objs > 0) {
		for (i = 0; i < num_objs; i++)
			put_unaligned_le32(objs[i], &pay_buf[i * 4]);
		ret = regmap_bulk_write(pd->regmap, SM5713_PD_REG_TX_PAYLOAD_00,
					pay_buf, num_objs * 4);
		if (ret)
			return ret;
	}

	return regmap_write(pd->regmap, SM5713_PD_REG_TX_REQ, SM5713_TX_SOP_REQ);
}

static void sm5713_pd_handle_src_cap(struct sm5713_pd *pd,
				     const u8 *pay, unsigned int num_objs)
{
	unsigned int best_pos = 0;
	unsigned int best_mv = 0;
	unsigned int best_ma = 0;
	unsigned int i;
	u32 rdo;
	int ret;

	for (i = 0; i < num_objs && i < PD_MAX_OBJS; i++) {
		u32 pdo = get_unaligned_le32(&pay[i * 4]);
		unsigned int type = (pdo >> 30) & 0x3;
		unsigned int mv, ma;

		if (type != 0)
			continue;

		mv = ((pdo >> 10) & 0x3FF) * 50;
		ma = (pdo & 0x3FF) * 10;

		dev_info(pd->dev, "PDO[%u]: %u mV, %u mA\n", i + 1, mv, ma);

		if (mv > PD_MAX_SINK_MV || mv == 0 || ma == 0)
			continue;

		if (mv > best_mv || (mv == best_mv && ma > best_ma)) {
			best_pos = i + 1;
			best_mv = mv;
			best_ma = min(ma, (unsigned int)PD_MAX_SINK_MA);
		}
	}

	if (!best_pos) {
		dev_warn(pd->dev, "no suitable fixed PDO <= %u mV\n", PD_MAX_SINK_MV);
		return;
	}

	pd->req_pos = best_pos;
	pd->req_mv = best_mv;
	pd->req_ma = best_ma;

	rdo = ((best_pos & 0x7) << 28) |
	      BIT(25) |
	      BIT(24) |
	      (((best_ma / 10) & 0x3FF) << 10) |
	      ((best_ma / 10) & 0x3FF);

	dev_info(pd->dev, "requesting PDO[%u]: %u mV, %u mA\n",
		 best_pos, best_mv, best_ma);

	ret = sm5713_pd_tx_msg(pd, PD_DATA_REQUEST, &rdo, 1);
	if (ret)
		dev_err(pd->dev, "failed to send PD Request: %d\n", ret);
}

static void sm5713_pd_set_vbus(struct sm5713_pd *pd, bool on)
{
	int ret;

	if (!pd->vbus || pd->vbus_on == on)
		return;

	if (on) {
		ret = regulator_enable(pd->vbus);
		if (ret) {
			dev_err(pd->dev, "failed to enable VBUS boost: %d\n", ret);
			return;
		}
	} else {
		ret = regulator_disable(pd->vbus);
		if (ret) {
			dev_err(pd->dev, "failed to disable VBUS boost: %d\n", ret);
			return;
		}
	}

	pd->vbus_on = on;
}

static void sm5713_pd_set_data_role(struct sm5713_pd *pd, enum typec_data_role role)
{
	bool host = (role == TYPEC_HOST);

	pd->data_role = role;
	regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL2, 0x01,
			   host ? 0x01 : 0x00);
	regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL1, 0xF0,
			   host ? 0xF0 : 0x00);

	if (pd->typec_port)
		typec_set_data_role(pd->typec_port, role);
	if (pd->role_sw)
		usb_role_switch_set_role(pd->role_sw,
					 host ? USB_ROLE_HOST : USB_ROLE_DEVICE);
}

static void sm5713_pd_register_partner(struct sm5713_pd *pd)
{
	struct typec_partner_desc desc = { };

	if (!pd->typec_port || pd->typec_partner)
		return;

	pd->typec_partner = typec_register_partner(pd->typec_port, &desc);
	if (IS_ERR(pd->typec_partner))
		pd->typec_partner = NULL;
}

static void sm5713_pd_drain_rx(struct sm5713_pd *pd)
{
	int count;

	for (count = 0; count < 8; count++) {
		u8 hdr_buf[2];
		u8 pay_buf[PD_MAX_OBJS * 4];
		unsigned int rx_src = 0, rx_buf_st = 0;
		u16 hdr;
		u8 msg_type, msg_id, num_objs;
		bool ext;
		int ret;

		ret = regmap_bulk_read(pd->regmap, SM5713_PD_REG_RX_HEADER_00,
				       hdr_buf, sizeof(hdr_buf));
		if (ret)
			break;

		hdr = get_unaligned_le16(hdr_buf);
		if (!hdr)
			break;

		msg_type = hdr & 0x1F;
		msg_id = (hdr >> 9) & 0x7;
		num_objs = (hdr >> 12) & 0x7;
		ext = !!(hdr & BIT(15));

		if (num_objs > PD_MAX_OBJS)
			num_objs = PD_MAX_OBJS;

		if (num_objs > 0) {
			ret = regmap_bulk_read(pd->regmap,
					       SM5713_PD_REG_RX_PAYLOAD_00,
					       pay_buf, num_objs * 4);
			if (ret)
				break;
		}

		regmap_read(pd->regmap, SM5713_PD_REG_RX_SRC, &rx_src);

		if (num_objs == 0 && msg_type == PD_CTRL_SOFT_RESET) {
			pd->stored_msg_id = -1;
		} else if ((rx_src & 0x0F) == 0 && !ext &&
			   msg_id != pd->stored_msg_id) {
			pd->stored_msg_id = msg_id;

			if (num_objs > 0 && msg_type == PD_DATA_SOURCE_CAP) {
				sm5713_pd_handle_src_cap(pd, pay_buf, num_objs);
			} else if (num_objs == 0 && msg_type == PD_CTRL_GET_SOURCE_CAP &&
				   pd->pwr_role == TYPEC_SOURCE) {
				u32 pdo = PD_SRC_PDO_5V_900MA;

				sm5713_pd_tx_msg(pd, PD_DATA_SOURCE_CAP, &pdo, 1);
			} else if (num_objs == 0 && msg_type == PD_CTRL_DR_SWAP) {
				enum typec_data_role next =
					(pd->data_role == TYPEC_HOST) ?
					TYPEC_DEVICE : TYPEC_HOST;

				sm5713_pd_tx_msg(pd, PD_CTRL_ACCEPT, NULL, 0);
				sm5713_pd_set_data_role(pd, next);
				dev_info(pd->dev, "PD DR_SWAP accepted -> %s\n",
					 next == TYPEC_HOST ? "HOST" : "DEVICE");
			} else if (num_objs == 0 && msg_type == PD_CTRL_PR_SWAP) {
				sm5713_pd_tx_msg(pd, PD_CTRL_REJECT, NULL, 0);
			} else if (num_objs == 0 && msg_type == PD_CTRL_ACCEPT) {
				if (pd->dr_swap_pending) {
					enum typec_data_role next =
						(pd->data_role == TYPEC_HOST) ?
						TYPEC_DEVICE : TYPEC_HOST;

					sm5713_pd_set_data_role(pd, next);
					pd->dr_swap_pending = false;
					pd->dr_swap_result = 0;
					complete(&pd->dr_swap_done);
					dev_info(pd->dev, "PD DR_SWAP -> %s\n",
						 next == TYPEC_HOST ? "HOST" : "DEVICE");
				} else {
					dev_info(pd->dev, "PD Request accepted (%u mV)\n",
						 pd->req_mv);
				}
			} else if (num_objs == 0 && msg_type == PD_CTRL_PS_RDY) {
				pd->pd_active = true;
				pd->cur_mv = pd->req_mv;
				pd->cur_ma = pd->req_ma;
				dev_info(pd->dev, "PD contract ready: %u mV, %u mA\n",
					 pd->cur_mv, pd->cur_ma);
				power_supply_changed(pd->psy);
			} else if (num_objs == 0 &&
				   (msg_type == PD_CTRL_REJECT ||
				    msg_type == PD_CTRL_WAIT)) {
				if (pd->dr_swap_pending) {
					pd->dr_swap_pending = false;
					pd->dr_swap_result = -EOPNOTSUPP;
					complete(&pd->dr_swap_done);
				} else {
					dev_warn(pd->dev, "PD Request rejected\n");
				}
			}
		}

		if (regmap_read(pd->regmap, SM5713_PD_REG_RX_BUF_ST, &rx_buf_st))
			break;
		if (rx_buf_st & SM5713_RX_BUF_EMPTY)
			break;
	}
}

static void sm5713_pd_set_sink_attached(struct sm5713_pd *pd, bool send_get_cap)
{
	sm5713_pd_set_vbus(pd, false);
	sm5713_muic_set_host_path(false);

	pd->attached = true;
	pd->stored_msg_id = -1;
	pd->pwr_role = TYPEC_SINK;

	regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL2, 0x03, 0x00);
	regmap_write(pd->regmap, SM5713_PD_REG_PD_CNTL1, 0x03);

	sm5713_pd_set_data_role(pd, TYPEC_DEVICE);
	if (pd->typec_port)
		typec_set_pwr_role(pd->typec_port, TYPEC_SINK);
	sm5713_pd_register_partner(pd);

	if (send_get_cap)
		sm5713_pd_tx_msg(pd, PD_CTRL_GET_SOURCE_CAP, NULL, 0);
}

static void sm5713_pd_set_source_attached(struct sm5713_pd *pd)
{
	pd->attached = true;
	pd->stored_msg_id = -1;
	pd->pwr_role = TYPEC_SOURCE;

	sm5713_pd_set_vbus(pd, true);
	sm5713_muic_set_host_path(true);

	regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL2, 0x03, 0x03);
	regmap_write(pd->regmap, SM5713_PD_REG_PD_CNTL1, 0xF3);

	sm5713_pd_set_data_role(pd, TYPEC_HOST);
	if (pd->typec_port)
		typec_set_pwr_role(pd->typec_port, TYPEC_SOURCE);
	sm5713_pd_register_partner(pd);
}

static void sm5713_pd_set_detached(struct sm5713_pd *pd)
{
	bool was_active = pd->pd_active;

	sm5713_pd_set_vbus(pd, false);
	sm5713_muic_set_host_path(false);

	pd->attached = false;
	pd->pd_active = false;
	pd->stored_msg_id = -1;
	pd->req_pos = 0;
	pd->req_mv = 0;
	pd->req_ma = 0;
	pd->cur_mv = 0;
	pd->cur_ma = 0;
	pd->pwr_role = TYPEC_SINK;
	pd->data_role = TYPEC_DEVICE;

	regmap_write(pd->regmap, SM5713_PD_REG_PD_CNTL1, 0x00);
	regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL2, 0x03, 0x00);

	if (pd->dr_swap_pending) {
		pd->dr_swap_pending = false;
		pd->dr_swap_result = -ENOTCONN;
		complete(&pd->dr_swap_done);
	}

	if (pd->typec_partner) {
		typec_unregister_partner(pd->typec_partner);
		pd->typec_partner = NULL;
	}
	if (pd->typec_port) {
		typec_set_pwr_role(pd->typec_port, TYPEC_SINK);
		typec_set_data_role(pd->typec_port, TYPEC_DEVICE);
	}
	if (pd->role_sw)
		usb_role_switch_set_role(pd->role_sw, USB_ROLE_NONE);

	if (was_active)
		power_supply_changed(pd->psy);
}

static irqreturn_t sm5713_pd_irq_thread(int irq, void *data)
{
	struct sm5713_pd *pd = data;
	u8 intr[5] = { 0 };
	u8 status[5] = { 0 };
	unsigned int cc_status = 0;
	int ret;

	mutex_lock(&pd->lock);

	ret = regmap_bulk_read(pd->regmap, SM5713_PD_REG_INT1, intr, sizeof(intr));
	if (ret)
		goto out;
	ret = regmap_bulk_read(pd->regmap, SM5713_PD_REG_STATUS1, status, sizeof(status));
	if (ret)
		goto out;

	if ((intr[0] & SM5713_INT1_DETACH) && !(status[0] & SM5713_INT1_ATTACH)) {
		sm5713_pd_set_detached(pd);
		goto out;
	}

	if ((intr[0] & SM5713_INT1_ATTACH) && (status[0] & SM5713_INT1_ATTACH)) {
		if (!regmap_read(pd->regmap, SM5713_PD_REG_CC_STATUS, &cc_status)) {
			u8 attach_type = cc_status & SM5713_CC_ATTACH_MASK;

			if (attach_type == SM5713_CC_ATTACH_SOURCE)
				sm5713_pd_set_sink_attached(pd, false);
			else if (attach_type == SM5713_CC_ATTACH_SINK)
				sm5713_pd_set_source_attached(pd);
		}
	}

	if (intr[3] & SM5713_INT4_HRST_RCVED) {
		pd->stored_msg_id = -1;
		pd->pd_active = false;
		pd->cur_mv = 5000;
		pd->cur_ma = 500;
		power_supply_changed(pd->psy);
		goto out;
	}

	if (intr[3] & SM5713_INT4_RX_DONE)
		sm5713_pd_drain_rx(pd);

	if (intr[3] & SM5713_INT4_TX_DISCARD)
		regmap_update_bits(pd->regmap, SM5713_PD_REG_PD_CNTL4, 0x08, 0x08);

out:
	mutex_unlock(&pd->lock);
	return IRQ_HANDLED;
}

static int sm5713_pd_reg_init(struct sm5713_pd *pd)
{
	static const u8 mask[5] = {
		(u8)~(SM5713_INT1_VBUSPOK | SM5713_INT1_VBUSUVLO |
		      SM5713_INT1_ATTACH | SM5713_INT1_DETACH),
		0xFF,
		0xFF,
		0x00,
		0xFF,
	};
	u8 intr[5];
	unsigned int status1 = 0, cc_status = 0, pd_state3 = 0;
	int ret;

	regmap_write(pd->regmap, SM5713_PD_REG_CC_CNTL1, 0x80);
	regmap_write(pd->regmap, SM5713_PD_REG_CC_CNTL2, 0x12);
	regmap_write(pd->regmap, SM5713_PD_REG_CORR_CNTL5, 0x00);
	regmap_write(pd->regmap, SM5713_PD_REG_CORR_CNTL4, 0x92);
	regmap_write(pd->regmap, 0xEE, 0x28);
	regmap_write(pd->regmap, 0x3D, 0x77);
	regmap_write(pd->regmap, 0x3E, 0x01);

	if (!regmap_read(pd->regmap, SM5713_PD_REG_PD_STATE3, &pd_state3) &&
	    (pd_state3 & 0x06))
		regmap_write(pd->regmap, SM5713_PD_REG_PD_CNTL4, 0x01);

	regmap_bulk_read(pd->regmap, SM5713_PD_REG_INT1, intr, sizeof(intr));

	ret = regmap_bulk_write(pd->regmap, SM5713_PD_REG_INT_MASK1,
				mask, sizeof(mask));
	if (ret)
		return ret;

	if (!regmap_read(pd->regmap, SM5713_PD_REG_STATUS1, &status1) &&
	    (status1 & SM5713_INT1_ATTACH) &&
	    !regmap_read(pd->regmap, SM5713_PD_REG_CC_STATUS, &cc_status)) {
		u8 attach_type = cc_status & SM5713_CC_ATTACH_MASK;

		if (attach_type == SM5713_CC_ATTACH_SOURCE)
			sm5713_pd_set_sink_attached(pd, true);
		else if (attach_type == SM5713_CC_ATTACH_SINK)
			sm5713_pd_set_source_attached(pd);
	}

	return 0;
}

static enum power_supply_property sm5713_pd_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_VOLTAGE_MAX,
	POWER_SUPPLY_PROP_CURRENT_MAX,
};

static int sm5713_pd_get_property(struct power_supply *psy,
				  enum power_supply_property psp,
				  union power_supply_propval *val)
{
	struct sm5713_pd *pd = power_supply_get_drvdata(psy);

	mutex_lock(&pd->lock);
	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = pd->pd_active ? 1 : 0;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_MAX:
		val->intval = pd->pd_active ? pd->cur_mv * 1000 : 0;
		break;
	case POWER_SUPPLY_PROP_CURRENT_MAX:
		val->intval = pd->pd_active ? pd->cur_ma * 1000 : 0;
		break;
	default:
		mutex_unlock(&pd->lock);
		return -EINVAL;
	}
	mutex_unlock(&pd->lock);

	return 0;
}

static const struct power_supply_desc sm5713_pd_desc = {
	.name = "sm5713-pd",
	.type = POWER_SUPPLY_TYPE_USB_PD,
	.properties = sm5713_pd_props,
	.num_properties = ARRAY_SIZE(sm5713_pd_props),
	.get_property = sm5713_pd_get_property,
};

static int sm5713_pd_pr_set(struct typec_port *port, enum typec_role role)
{
	struct sm5713_pd *pd = typec_get_drvdata(port);
	int ret;

	mutex_lock(&pd->lock);
	if (!pd->attached) {
		mutex_unlock(&pd->lock);
		return -ENOTCONN;
	}
	if (pd->pwr_role == role) {
		mutex_unlock(&pd->lock);
		return 0;
	}

	dev_info(pd->dev, "requesting PR_SWAP -> %s\n",
		 role == TYPEC_SOURCE ? "SOURCE" : "SINK");
	ret = sm5713_pd_tx_msg(pd, PD_CTRL_PR_SWAP, NULL, 0);
	mutex_unlock(&pd->lock);

	return ret;
}

static int sm5713_pd_dr_set(struct typec_port *port, enum typec_data_role role)
{
	struct sm5713_pd *pd = typec_get_drvdata(port);
	int ret;

	mutex_lock(&pd->lock);
	if (!pd->attached) {
		mutex_unlock(&pd->lock);
		return -ENOTCONN;
	}
	if (pd->data_role == role) {
		mutex_unlock(&pd->lock);
		return 0;
	}

	dev_info(pd->dev, "requesting DR_SWAP -> %s\n",
		 role == TYPEC_HOST ? "HOST" : "DEVICE");
	reinit_completion(&pd->dr_swap_done);
	pd->dr_swap_pending = true;
	pd->dr_swap_result = -ETIMEDOUT;

	ret = sm5713_pd_tx_msg(pd, PD_CTRL_DR_SWAP, NULL, 0);
	mutex_unlock(&pd->lock);
	if (ret) {
		mutex_lock(&pd->lock);
		pd->dr_swap_pending = false;
		mutex_unlock(&pd->lock);
		return ret;
	}

	if (!wait_for_completion_timeout(&pd->dr_swap_done,
					 msecs_to_jiffies(500))) {
		mutex_lock(&pd->lock);
		pd->dr_swap_pending = false;
		mutex_unlock(&pd->lock);
		return -ETIMEDOUT;
	}

	return pd->dr_swap_result;
}

static const struct typec_operations sm5713_pd_typec_ops = {
	.dr_set = sm5713_pd_dr_set,
	.pr_set = sm5713_pd_pr_set,
};

static int sm5713_pd_probe(struct i2c_client *client)
{
	struct power_supply_config psy_cfg = {};
	struct typec_capability typec_cap = {
		.type = TYPEC_PORT_DRP,
		.data = TYPEC_PORT_DRD,
		.revision = 0x0120,
		.pd_revision = 0x0200,
		.prefer_role = TYPEC_SINK,
		.ops = &sm5713_pd_typec_ops,
	};
	struct sm5713_pd *pd;
	unsigned int val;
	int ret;

	pd = devm_kzalloc(&client->dev, sizeof(*pd), GFP_KERNEL);
	if (!pd)
		return -ENOMEM;

	pd->dev = &client->dev;
	pd->stored_msg_id = -1;
	pd->pwr_role = TYPEC_SINK;
	pd->data_role = TYPEC_DEVICE;
	mutex_init(&pd->lock);
	init_completion(&pd->dr_swap_done);
	i2c_set_clientdata(client, pd);

	pd->regmap = devm_regmap_init_i2c(client, &sm5713_pd_regmap_config);
	if (IS_ERR(pd->regmap))
		return PTR_ERR(pd->regmap);

	ret = regmap_read(pd->regmap, SM5713_PD_REG_STATUS1, &val);
	if (ret)
		return dev_err_probe(&client->dev, ret,
				     "SM5713 USB-PD not responding\n");

	pd->vbus = devm_regulator_get_optional(&client->dev, "vbus");
	if (IS_ERR(pd->vbus)) {
		if (PTR_ERR(pd->vbus) == -ENODEV)
			pd->vbus = NULL;
		else
			return dev_err_probe(&client->dev, PTR_ERR(pd->vbus),
					     "failed to get vbus regulator\n");
	}

	pd->role_sw = usb_role_switch_get(&client->dev);
	if (IS_ERR(pd->role_sw))
		return dev_err_probe(&client->dev, PTR_ERR(pd->role_sw),
				     "failed to get usb-role-switch\n");

	typec_cap.driver_data = pd;
	pd->typec_port = typec_register_port(&client->dev, &typec_cap);
	if (IS_ERR(pd->typec_port)) {
		dev_warn(&client->dev, "failed to register Type-C port: %ld\n",
			 PTR_ERR(pd->typec_port));
		pd->typec_port = NULL;
	}

	psy_cfg.drv_data = pd;
	psy_cfg.of_node = client->dev.of_node;
	pd->psy = devm_power_supply_register(&client->dev, &sm5713_pd_desc,
					     &psy_cfg);
	if (IS_ERR(pd->psy)) {
		ret = PTR_ERR(pd->psy);
		goto err_typec;
	}

	mutex_lock(&pd->lock);
	ret = sm5713_pd_reg_init(pd);
	mutex_unlock(&pd->lock);
	if (ret)
		goto err_typec;

	if (client->irq) {
		ret = devm_request_threaded_irq(&client->dev, client->irq,
						NULL, sm5713_pd_irq_thread,
						IRQF_TRIGGER_LOW | IRQF_ONESHOT,
						"sm5713-pd", pd);
		if (ret) {
			ret = dev_err_probe(&client->dev, ret,
					    "failed to request PD IRQ\n");
			goto err_typec;
		}
	}

	dev_info(&client->dev, "SM5713 USB-PD DRP initialized\n");
	return 0;

err_typec:
	sm5713_pd_set_vbus(pd, false);
	if (pd->typec_partner)
		typec_unregister_partner(pd->typec_partner);
	if (pd->typec_port)
		typec_unregister_port(pd->typec_port);
	usb_role_switch_put(pd->role_sw);
	return ret;
}

static void sm5713_pd_remove(struct i2c_client *client)
{
	struct sm5713_pd *pd = i2c_get_clientdata(client);

	mutex_lock(&pd->lock);
	sm5713_pd_set_vbus(pd, false);
	mutex_unlock(&pd->lock);

	if (pd->typec_partner)
		typec_unregister_partner(pd->typec_partner);
	if (pd->typec_port)
		typec_unregister_port(pd->typec_port);
	usb_role_switch_put(pd->role_sw);
}

static const struct of_device_id sm5713_pd_of_match[] = {
	{ .compatible = "samsung,sm5713-usbpd" },
	{ }
};
MODULE_DEVICE_TABLE(of, sm5713_pd_of_match);

static const struct i2c_device_id sm5713_pd_id[] = {
	{ "sm5713-usbpd", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, sm5713_pd_id);

static struct i2c_driver sm5713_pd_driver = {
	.driver = {
		.name = "sm5713-usbpd",
		.of_match_table = sm5713_pd_of_match,
	},
	.probe = sm5713_pd_probe,
	.remove = sm5713_pd_remove,
	.id_table = sm5713_pd_id,
};
module_i2c_driver(sm5713_pd_driver);

MODULE_DESCRIPTION("Silicon Mitus SM5713 USB-PD sink driver");
MODULE_LICENSE("GPL");
