/*
 * drivers/media/platform/exynos/mfc/mfc_mem.c
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/iommu.h>
#include <linux/vmalloc.h>
#include <asm/cacheflush.h>
#include "mfc_mem.h"

struct vb2_mem_ops *mfc_mem_ops(void)
{
	return (struct vb2_mem_ops *)&vb2_dma_sg_memops;
}

void mfc_mem_clean(struct mfc_dev *dev,
			struct mfc_special_buf *special_buf,
			off_t offset, size_t size)
{
	/* Coherent DMA memory is used for special_buf */
	dma_wmb();
}

void mfc_mem_invalidate(struct mfc_dev *dev,
			struct mfc_special_buf *special_buf,
			off_t offset, size_t size)
{
	/* Coherent DMA memory is used for special_buf */
	dma_rmb();
}

int mfc_mem_get_user_shared_handle(struct mfc_ctx *ctx,
	struct mfc_user_shared_handle *handle)
{
	struct iosys_map map;
	int ret = 0;

	handle->dma_buf = dma_buf_get(handle->fd);
	if (IS_ERR(handle->dma_buf)) {
		mfc_err_ctx("Failed to import fd\n");
		ret = PTR_ERR(handle->dma_buf);
		goto import_dma_fail;
	}

	ret = dma_buf_vmap(handle->dma_buf, &map);
	if (ret || iosys_map_is_null(&map)) {
		mfc_err_ctx("Failed to get kernel virtual address\n");
		ret = -EINVAL;
		goto map_kernel_fail;
	}
	handle->vaddr = map.vaddr;

	return 0;

map_kernel_fail:
	handle->vaddr = NULL;
	dma_buf_put(handle->dma_buf);

import_dma_fail:
	handle->dma_buf = NULL;
	handle->fd = -1;
	return ret;
}

void mfc_mem_cleanup_user_shared_handle(struct mfc_ctx *ctx,
		struct mfc_user_shared_handle *handle)
{
	if (handle->vaddr) {
		struct iosys_map map = IOSYS_MAP_INIT_VADDR(handle->vaddr);

		dma_buf_vunmap(handle->dma_buf, &map);
	}
	if (handle->dma_buf)
		dma_buf_put(handle->dma_buf);

	handle->dma_buf = NULL;
	handle->vaddr = NULL;
	handle->fd = -1;
}

#define MFC_FW_FIXED_IOVA	0x10000000UL

int mfc_mem_ion_alloc(struct mfc_dev *dev,
		struct mfc_special_buf *special_buf)
{
	if (special_buf->buftype == MFCBUF_NORMAL_FW) {
		struct iommu_domain *domain = iommu_get_domain_for_dev(dev->device);
		size_t aligned_size = PAGE_ALIGN(special_buf->size);
		unsigned int order = get_order(aligned_size);
		unsigned int nr_pages = aligned_size >> PAGE_SHIFT;
		struct page *page;
		struct page **pages;
		unsigned int i;
		int ret;

		if (!domain) {
			mfc_err_dev("No IOMMU domain for MFC FW\n");
			return -ENODEV;
		}

		page = alloc_pages(GFP_KERNEL | __GFP_ZERO, order);
		if (!page)
			return -ENOMEM;

		pages = kvmalloc_array(nr_pages, sizeof(struct page *), GFP_KERNEL);
		if (!pages) {
			__free_pages(page, order);
			return -ENOMEM;
		}
		for (i = 0; i < nr_pages; i++)
			pages[i] = page + i;

		dcache_clean_inval_poc((unsigned long)page_address(page),
				(unsigned long)page_address(page) + aligned_size);

		special_buf->vaddr = vmap(pages, nr_pages, VM_MAP,
				pgprot_writecombine(PAGE_KERNEL));
		kvfree(pages);
		if (!special_buf->vaddr) {
			__free_pages(page, order);
			return -ENOMEM;
		}

		ret = iommu_map(domain, MFC_FW_FIXED_IOVA, page_to_phys(page),
				aligned_size, IOMMU_READ | IOMMU_WRITE, GFP_KERNEL);
		if (ret) {
			vunmap(special_buf->vaddr);
			special_buf->vaddr = NULL;
			__free_pages(page, order);
			return ret;
		}

		special_buf->daddr = MFC_FW_FIXED_IOVA;
		special_buf->dma_buf = NULL;
		special_buf->attachment = NULL;
		special_buf->sgt = NULL;
		return 0;
	}

	special_buf->vaddr = dma_alloc_coherent(dev->device,
			special_buf->size, &special_buf->daddr, GFP_KERNEL);
	if (!special_buf->vaddr) {
		mfc_err_dev("Failed to allocate coherent DMA buffer (size %zu)\n",
				special_buf->size);
		special_buf->daddr = 0;
		return -ENOMEM;
	}

	special_buf->dma_buf = NULL;
	special_buf->attachment = NULL;
	special_buf->sgt = NULL;

	return 0;
}

void mfc_mem_ion_free(struct mfc_dev *dev,
		struct mfc_special_buf *special_buf)
{
	if (special_buf->buftype == MFCBUF_NORMAL_FW) {
		struct iommu_domain *domain = iommu_get_domain_for_dev(dev->device);
		size_t aligned_size = PAGE_ALIGN(special_buf->size);
		struct page *page = special_buf->vaddr ?
			vmalloc_to_page(special_buf->vaddr) : NULL;

		if (domain && special_buf->daddr)
			iommu_unmap(domain, special_buf->daddr, aligned_size);
		if (special_buf->vaddr)
			vunmap(special_buf->vaddr);
		if (page)
			__free_pages(page, get_order(aligned_size));
	} else if (special_buf->vaddr) {
		dma_free_coherent(dev->device, special_buf->size,
				special_buf->vaddr, special_buf->daddr);
	}

	special_buf->dma_buf = NULL;
	special_buf->attachment = NULL;
	special_buf->sgt = NULL;
	special_buf->daddr = 0;
	special_buf->vaddr = NULL;
}

void mfc_bufcon_put_daddr(struct mfc_ctx *ctx, struct mfc_buf *mfc_buf, int plane)
{
}

int mfc_bufcon_get_daddr(struct mfc_ctx *ctx, struct mfc_buf *mfc_buf,
					struct dma_buf *bufcon_dmabuf, int plane)
{
	return -ENODEV;
}

void mfc_put_iovmm(struct mfc_ctx *ctx, int num_planes, int index, int spare)
{
	struct mfc_dec *dec = ctx->dec_priv;
	int i;

	for (i = 0; i < num_planes; i++) {
		if (dec->assigned_sgt[index][spare][i]) {
			mfc_debug(2, "[IOVMM] index %d buf[%d] addr: %#llx\n",
					index, i, dec->assigned_addr[index][spare][i]);
			dma_buf_unmap_attachment(dec->assigned_attach[index][spare][i],
					dec->assigned_sgt[index][spare][i], DMA_BIDIRECTIONAL);
		}
		if (dec->assigned_attach[index][spare][i])
			dma_buf_detach(dec->assigned_dmabufs[index][spare][i], dec->assigned_attach[index][spare][i]);
		if (dec->assigned_dmabufs[index][spare][i])
			dma_buf_put(dec->assigned_dmabufs[index][spare][i]);

		dec->assigned_addr[index][spare][i] = 0;
		dec->assigned_sgt[index][spare][i] = NULL;
		dec->assigned_attach[index][spare][i] = NULL;
		dec->assigned_dmabufs[index][spare][i] = NULL;
	}

	dec->assigned_refcnt[index]--;
	mfc_debug(2, "[IOVMM] index %d ref %d\n", index, dec->assigned_refcnt[index]);
}

void mfc_get_iovmm(struct mfc_ctx *ctx, struct vb2_buffer *vb)
{
	struct mfc_dev *dev = ctx->dev;
	struct mfc_dec *dec = ctx->dec_priv;
	int i, mem_get_count = 0;
	int index = vb->index;

	for (i = 0; i < ctx->dst_fmt->mem_planes; i++) {
		mem_get_count++;

		dec->assigned_dmabufs[index][0][i] = dma_buf_get(vb->planes[i].m.fd);
		if (IS_ERR(dec->assigned_dmabufs[index][0][i])) {
			mfc_err_ctx("[IOVMM] Failed to dma_buf_get (err %ld)\n",
					PTR_ERR(dec->assigned_dmabufs[index][0][i]));
			dec->assigned_dmabufs[index][0][i] = NULL;
			goto err_iovmm;
		}

		dec->assigned_attach[index][0][i] = dma_buf_attach(dec->assigned_dmabufs[index][0][i], dev->device);
		if (IS_ERR(dec->assigned_attach[index][0][i])) {
			mfc_err_ctx("[IOVMM] Failed to get dma_buf_attach (err %ld)\n",
					PTR_ERR(dec->assigned_attach[index][0][i]));
			dec->assigned_attach[index][0][i] = NULL;
			goto err_iovmm;
		}

		dec->assigned_sgt[index][0][i] = dma_buf_map_attachment(dec->assigned_attach[index][0][i],
				DMA_BIDIRECTIONAL);
		if (IS_ERR(dec->assigned_sgt[index][0][i])) {
			mfc_err_ctx("[IOVMM] Failed to map attachment (err %ld)\n",
					PTR_ERR(dec->assigned_sgt[index][0][i]));
			dec->assigned_sgt[index][0][i] = NULL;
			goto err_iovmm;
		}

		dec->assigned_addr[index][0][i] = sg_dma_address(dec->assigned_sgt[index][0][i]->sgl);
		if (IS_ERR_VALUE(dec->assigned_addr[index][0][i])) {
			mfc_err_ctx("[IOVMM] Failed to allocate iova (err 0x%p)\n",
					&dec->assigned_addr[index][0][i]);
			dec->assigned_addr[index][0][i] = 0;
			goto err_iovmm;
		}
		mfc_debug(2, "[IOVMM] index %d buf[%d] addr: %#llx\n",
				index, i, dec->assigned_addr[index][0][i]);
	}

	dec->assigned_refcnt[index]++;
	mfc_debug(2, "[IOVMM] index %d ref %d\n", index, dec->assigned_refcnt[index]);

	return;

err_iovmm:
	dec->assigned_refcnt[index]++;
	mfc_put_iovmm(ctx, mem_get_count, index, 0);
}

void mfc_move_iovmm_to_spare(struct mfc_ctx *ctx, int num_planes, int index)
{
	struct mfc_dec *dec = ctx->dec_priv;
	int i;

	for (i = 0; i < num_planes; i++) {
		dec->assigned_addr[index][1][i] = dec->assigned_addr[index][0][i];
		dec->assigned_sgt[index][1][i] = dec->assigned_sgt[index][0][i];
		dec->assigned_attach[index][1][i] = dec->assigned_attach[index][0][i];
		dec->assigned_dmabufs[index][1][i] = dec->assigned_dmabufs[index][0][i];
		dec->assigned_addr[index][0][i] = 0;
		dec->assigned_sgt[index][0][i] = NULL;
		dec->assigned_attach[index][0][i] = NULL;
		dec->assigned_dmabufs[index][0][i] = NULL;
	}

	mfc_debug(2, "[IOVMM] moved DPB[%d] to spare\n", index);
}

void mfc_cleanup_assigned_iovmm(struct mfc_ctx *ctx)
{
	struct mfc_dev *dev = ctx->dev;
	struct mfc_dec *dec = ctx->dec_priv;
	int i;

	mutex_lock(&dec->dpb_mutex);

	for (i = 0; i < MFC_MAX_DPBS; i++) {
		if (dec->assigned_refcnt[i] == 0) {
			continue;
		} else if (dec->assigned_refcnt[i] == 1) {
			mfc_put_iovmm(ctx, ctx->dst_fmt->mem_planes, i, 0);
		} else if (dec->assigned_refcnt[i] == 2) {
			mfc_put_iovmm(ctx, ctx->dst_fmt->mem_planes, i, 0);
			mfc_put_iovmm(ctx, ctx->dst_fmt->mem_planes, i, 1);
		} else {
			mfc_err_ctx("[IOVMM] index %d invalid refcnt %d\n", i, dec->assigned_refcnt[i]);
			MFC_TRACE_CTX("DPB[%d] invalid refcnt %d\n", i,	dec->assigned_refcnt[i]);
		}
	}

	mutex_unlock(&dec->dpb_mutex);
}
