/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __ASM_EXYNOS_SMC_H
#define __ASM_EXYNOS_SMC_H

#include <linux/arm-smccc.h>
#include <linux/types.h>

#define SMC_CMD_REG			(-101)

#define SMC_REG_CLASS_CP15		(0x0 << 30)
#define SMC_REG_CLASS_SFR_W		(0x1 << 30)
#define SMC_REG_CLASS_SFR_R		(0x3 << 30)
#define SMC_REG_CLASS_MASK		(0x3 << 30)
#define SMC_REG_ID_SFR_W(ADDR)		(SMC_REG_CLASS_SFR_W | ((ADDR) >> 2))
#define SMC_REG_ID_SFR_R(ADDR)		(SMC_REG_CLASS_SFR_R | ((ADDR) >> 2))

#define SMC_PROTECTION_SET		(0x82002010)
#define SMC_DRM_FW_LOADING		(0x82002011)
#define SMC_DCPP_SUPPORT		(0x82002012)
#define SMC_DRM_SECBUF_PROT		(0x82002020)
#define SMC_DRM_SECBUF_UNPROT		(0x82002021)
#define SMC_DRM_G2D_CMD_DATA		(0x8200202d)
#define SMC_DRM_SECBUF_CFW_PROT		(0x82002030)
#define SMC_DRM_SECBUF_CFW_UNPROT	(0x82002031)
#define SMC_DRM_PPMP_PROT		(0x82002110)
#define SMC_DRM_PPMP_UNPROT		(0x82002111)
#define SMC_DRM_PPMP_MFCFW_PROT		(0x82002112)
#define SMC_DRM_PPMP_MFCFW_UNPROT	(0x82002113)
#define MC_FC_SET_CFW_PROT		(0x82002040)
#define SMC_DRM_SEC_SMMU_INFO		(0x820020D0)
#define MC_FC_DRM_SET_CFW_PROT		(0x10000000)
#define SMC_SRPMB_WSM			(0x82003811)

#define SMC_SECCAM_SETENV		(0x82002130)
#define SMC_SECCAM_INIT			(0x82002131)
#define SMC_SECCAM_SYSREG_PROT		(0x82002132)
#define SMC_SECCAM_INIT_NSBUF		(0x82002134)
#define SMC_SECCAM_PREPARE		(0x82002135)
#define SMC_SECCAM_UNPREPARE		(0x82002136)
#define SMC_SECCAM_GETSTATUS		(0x82002137)

static inline int exynos_smc(unsigned long cmd, unsigned long arg1,
			     unsigned long arg2, unsigned long arg3)
{
	struct arm_smccc_res res;

	arm_smccc_smc(cmd, arg1, arg2, arg3, 0, 0, 0, 0, &res);
	return (int)res.a0;
}

static inline int exynos_smc_readsfr(unsigned long addr, unsigned long *val)
{
	struct arm_smccc_res res;

	arm_smccc_smc(SMC_CMD_REG, SMC_REG_ID_SFR_R((u32)addr), 0, 0,
		      0, 0, 0, 0, &res);
	if (res.a0 == 0 && val)
		*val = res.a2;
	return (int)res.a0;
}

#endif /* __ASM_EXYNOS_SMC_H */
