// SPDX-License-Identifier: GPL-2.0-only

#include <linux/rpmb.h>
#include <linux/slab.h>
#include <linux/unaligned.h>
#include <scsi/scsi_cmnd.h>
#include <scsi/scsi_device.h>
#include <scsi/scsi_proto.h>
#include <ufs/ufshcd.h>

#include "ufshcd-priv.h"

#define UFS_SECU_PROT_RPMB		0xec
#define UFS_SECU_PROT_SPEC_RPMB		0x0001

#ifndef RPMB_PROGRAM_KEY
struct rpmb_frame {
	u8     stuff[196];
	u8     key_mac[32];
	u8     data[256];
	u8     nonce[16];
	__be32 write_counter;
	__be16 addr;
	__be16 block_count;
	__be16 result;
	__be16 req_resp;
};

#define RPMB_PROGRAM_KEY       0x1
#define RPMB_GET_WRITE_COUNTER 0x2
#define RPMB_WRITE_DATA        0x3
#define RPMB_READ_DATA         0x4
#define RPMB_RESULT_READ       0x5
#endif

#define UFS_RPMB_FRAME_SIZE		sizeof(struct rpmb_frame)
#define UFS_RPMB_TIMEOUT		(30 * HZ)
#define UFS_RPMB_RETRIES		3

static int ufs_rpmb_security_cmd(struct scsi_device *sdev, bool out, u8 *buf,
				 unsigned int len)
{
	u8 cdb[12] = {
		out ? SECURITY_PROTOCOL_OUT : SECURITY_PROTOCOL_IN,
		UFS_SECU_PROT_RPMB,
		UFS_SECU_PROT_SPEC_RPMB >> 8, UFS_SECU_PROT_SPEC_RPMB & 0xff,
	};
	struct scsi_sense_hdr sshdr;
	const struct scsi_exec_args args = { .sshdr = &sshdr };
	int ret, i;

	put_unaligned_be32(len, &cdb[6]);

	for (i = 0; i < UFS_RPMB_RETRIES; i++) {
		ret = scsi_execute_cmd(sdev, cdb,
				       out ? REQ_OP_DRV_OUT : REQ_OP_DRV_IN,
				       buf, len, UFS_RPMB_TIMEOUT, 0, &args);
		if (ret > 0 && scsi_sense_valid(&sshdr) &&
		    sshdr.sense_key == UNIT_ATTENTION)
			continue;
		break;
	}

	if (ret > 0) {
		sdev_printk(KERN_ERR, sdev, "RPMB %s failed: result 0x%x\n",
			    out ? "OUT" : "IN", ret);
		return -EIO;
	}
	return ret;
}

static int ufs_rpmb_route_frames(struct device *dev, u8 *req,
				 unsigned int req_len, u8 *resp,
				 unsigned int resp_len)
{
	struct scsi_device *sdev = to_scsi_device(dev);
	struct rpmb_frame *frm = (struct rpmb_frame *)req;
	struct rpmb_frame *result;
	bool write;
	u8 *buf;
	int ret;

	if (req_len < UFS_RPMB_FRAME_SIZE || req_len % UFS_RPMB_FRAME_SIZE ||
	    resp_len < UFS_RPMB_FRAME_SIZE || resp_len % UFS_RPMB_FRAME_SIZE)
		return -EINVAL;

	switch (be16_to_cpu(frm->req_resp)) {
	case RPMB_PROGRAM_KEY:
	case RPMB_WRITE_DATA:
		write = true;
		break;
	case RPMB_GET_WRITE_COUNTER:
	case RPMB_READ_DATA:
		write = false;
		break;
	default:
		return -EINVAL;
	}

	buf = kmalloc(max(req_len, resp_len), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	memcpy(buf, req, req_len);
	ret = ufs_rpmb_security_cmd(sdev, true, buf, req_len);
	if (ret)
		goto out;

	if (write) {
		result = (struct rpmb_frame *)buf;
		memset(result, 0, UFS_RPMB_FRAME_SIZE);
		result->req_resp = cpu_to_be16(RPMB_RESULT_READ);
		ret = ufs_rpmb_security_cmd(sdev, true, buf, UFS_RPMB_FRAME_SIZE);
		if (ret)
			goto out;
	}

	ret = ufs_rpmb_security_cmd(sdev, false, buf, resp_len);
	if (!ret)
		memcpy(resp, buf, resp_len);
out:
	kfree(buf);
	return ret;
}

void ufs_rpmb_register(struct ufs_hba *hba, struct scsi_device *sdev_rpmb)
{
	struct ufs_dev_info *info = &hba->dev_info;
	struct rpmb_descr descr = {
		.type = RPMB_TYPE_UFS,
		.route_frames = ufs_rpmb_route_frames,
	};
	u8 *id;
	size_t model_len = info->model ? strlen(info->model) : 0;
	struct rpmb_dev *rdev;

	descr.dev_id_len = sizeof(info->wmanufacturerid) + model_len;
	id = kzalloc(descr.dev_id_len, GFP_KERNEL);
	if (!id)
		return;
	put_unaligned_be16(info->wmanufacturerid, id);
	if (model_len)
		memcpy(id + sizeof(info->wmanufacturerid), info->model, model_len);
	descr.dev_id = id;

	rdev = rpmb_dev_register(&sdev_rpmb->sdev_gendev, &descr);
	kfree(id);
	if (IS_ERR(rdev)) {
		dev_err(hba->dev, "RPMB device registration failed: %ld\n",
			PTR_ERR(rdev));
		return;
	}
	hba->rpmb_dev = rdev;
	dev_info(hba->dev, "RPMB W-LU registered as %s\n", dev_name(&rdev->dev));
}

void ufs_rpmb_unregister(struct ufs_hba *hba)
{
	if (!hba->rpmb_dev)
		return;
	rpmb_dev_unregister(hba->rpmb_dev);
	hba->rpmb_dev = NULL;
}
