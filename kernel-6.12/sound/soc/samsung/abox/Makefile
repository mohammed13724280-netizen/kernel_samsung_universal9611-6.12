ccflags-y += -I$(src) -I$(src)/..

obj-$(CONFIG_SND_SOC_SAMSUNG_ABOX) += snd-soc-samsung-abox.o
snd-soc-samsung-abox-y := abox_util.o abox_dbg.o abox_dump.o abox_log.o abox_gic.o abox.o abox_rdma.o abox_wdma.o abox_if.o abox_effect.o abox_vss.o abox_failsafe.o abox_vdma.o abox_bt.o abox_mmapfd.o
snd-soc-samsung-abox-$(CONFIG_SEC_SND_SYNCHRONIZED_IPC) += abox_synchronized_ipc.o
snd-soc-samsung-abox-$(CONFIG_SEC_SND_SYNCHRONIZED_IPC_RICHTEK) += abox_synchronized_ipc_richtek.o
snd-soc-samsung-abox-$(CONFIG_SEC_SND_ADAPTATION) += abox_adaptation.o
ifeq ($(CONFIG_SND_SOC_SAMSUNG_ABOX),m)
snd-soc-samsung-abox-$(CONFIG_SND_SOC_SAMSUNG_AUDIO) += ../sec_audio_sysfs.o ../sec_audio_debug.o
endif
