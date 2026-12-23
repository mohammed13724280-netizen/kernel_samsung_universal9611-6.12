subdir-ccflags-y += -I$(srctree)/drivers/misc/tzdev/include
subdir-ccflags-y += -I$(srctree)/drivers/misc/tzdev
# 6.x kbuild: KBUILD_SRC is gone, the source root is $(srctree)
ccflags-$(CONFIG_TZDEV_DEPLOY_TZAR) += -D"_STR(s)=\#s" -D"KBUILD_SRC=_STR($(srctree))"
# Vendor code, kept close to the 4.14 original: none of its non-static
# functions have prototypes in a shared header, and fallthroughs are bare.
subdir-ccflags-y += -Wno-missing-prototypes -Wno-implicit-fallthrough

obj-$(CONFIG_TZDEV)			+= tzdev_drv.o

tzdev_drv-y := lib/circ_buf.o lib/circ_buf_packet.o \
	teec/context.o teec/misc.o teec/session.o teec/shared_memory.o \
	sysdep.o tz_cdev.o tz_cred.o tz_iwio.o tz_iwservice.o \
	tz_iwsock.o tz_mem.o tz_platform.o tz_ree_time.o tz_uiwsock.o \
	tzdev.o umem.o

tzdev_drv-$(CONFIG_TZDEV_SRPMB)		+= tz_srpmb.o
tzdev_drv-$(CONFIG_TZDEV_KTHREADS_NOTIFIER) += tz_kthread_pool_notifier.o
tzdev_drv-$(CONFIG_TZDEV_KTHREADS_SMPBOOT)  += tz_kthread_pool_smpboot.o

ifeq ($(CONFIG_SOC_EXYNOS9820), y)
tzdev_drv-$(CONFIG_ION_FD2PHYS)		+= ion_fd2phys_v1.o
ccflags-y += -DTZDEV_BOOST_CLUSTER_2
else ifneq ($(CONFIG_SOC_EXYNOS9610)$(CONFIG_ARCH_EXYNOS),)
# 6.18 port: CONFIG_ARCH_EXYNOS stands in for the vendor CONFIG_SOC_EXYNOS9610
tzdev_drv-$(CONFIG_ION_FD2PHYS)		+= ion_fd2phys_v1.o
ccflags-y += -DTZDEV_BOOST_CLUSTER_1
else
tzdev_drv-$(CONFIG_ION_FD2PHYS)		+= ion_fd2phys.o
ccflags-y += -DTZDEV_BOOST_CLUSTER_1
endif
tzdev_drv-$(CONFIG_MSM_SCM)		+= tz_msm_platform.o
tzdev_drv-$(CONFIG_TZDEV_BOOST)		+= tz_boost.o
tzdev_drv-$(CONFIG_TZDEV_CMA)		+= tz_cma.o
tzdev_drv-$(CONFIG_TZDEV_DEPLOY_TZAR)	+= tz_deploy_tzar.o
tzdev_drv-$(CONFIG_TZDEV_HOTPLUG)	+= tz_hotplug.o
tzdev_drv-$(CONFIG_TZIRS)		+= tzirs.o
tzdev_drv-$(CONFIG_TZLOG)		+= tz_iwlog.o
tzdev_drv-$(CONFIG_TZLOG_POLLING)	+= tz_iwlog_polling.o
tzdev_drv-$(CONFIG_TZPROFILER)		+= tzprofiler.o
tzdev_drv-$(CONFIG_TZTUI)		+= tztui_fts.o
tzdev_drv-$(CONFIG_TZ_BOOT_LOG)		+= tz_iw_boot_log.o
tzdev_drv-$(CONFIG_TZ_NWFS)		+= tz_fsdev.o
tzdev_drv-$(CONFIG_TZ_PANIC_DUMP)	+= tz_panic_dump.o
tzdev_drv-$(CONFIG_TZ_TELEMETRY)	+= tz_telemetry.o
tzdev_drv-$(CONFIG_TZ_TRANSPORT)	+= tz_transport.o

obj-$(CONFIG_TZDEV_DEBUG)		+= tests/
