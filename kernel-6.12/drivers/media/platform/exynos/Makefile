# SPDX-License-Identifier: GPL-2.0
obj-$(CONFIG_VIDEO_EXYNOS_MFC)	+= mfc/
obj-$(CONFIG_VIDEO_EXYNOS_SCALER)	+= scaler/
obj-$(CONFIG_VIDEO_EXYNOS_SMFC)	+= smfc/
obj-$(CONFIG_VIDEO_EXYNOS_CAMERA_POSTPROCESS)	+= camera-pp/
obj-$(CONFIG_VIDEO_EXYNOS_FIMC_IS2)	+= fimc-is2/
ifeq ($(CONFIG_VIDEO_EXYNOS_FIMC_IS2),m)
obj-y += fimc-is-mem-early.o
CFLAGS_fimc-is-mem-early.o += -I$(srctree)/drivers/media/platform/exynos/fimc-is2/include \
	-I$(srctree)/drivers/media/platform/exynos/fimc-is2 \
	-I$(srctree)/drivers/media/platform/exynos/fimc-is2/ischain/fimc-is-v6_10_0 \
	-I$(srctree)/drivers/media/platform/exynos/fimc-is2/vendor/mcd_v2
endif
