/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ABOX_DMABUF_CONTAINER_SHIM_H
#define _ABOX_DMABUF_CONTAINER_SHIM_H

#include <linux/dma-buf.h>
#include <linux/errno.h>

static inline int dmabuf_container_get_count(struct dma_buf *dmabuf)
{
	return -ENODEV;
}

#endif
