// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *
 * Common Clock Framework support for Exynos9610 SoC.
 */

#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/mod_devicetable.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>

#include <dt-bindings/clock/samsung,exynos9610-cmu.h>

#include "clk.h"
#include "clk-exynos-arm64.h"

/* NOTE: Must be equal to the last clock ID increased by one */
#define CLKS_NR_TOP			(CLK_GOUT_OTP + 1)
#define CLKS_NR_APM			(CLK_GOUT_APM_WDT_APM_PCLK + 1)
#define CLKS_NR_CAM			(CLK_GOUT_CAM_SYSREG_CAM_PCLK + 1)
#define CLKS_NR_CMGP			(CLK_GOUT_CMGP_USI04_PCLK + 1)
#define CLKS_NR_CORE			(CLK_GOUT_CORE_TREX_P_CORE_PCLK_P_CORE + 1)
#define CLKS_NR_DISPAUD			(CLK_GOUT_DISPAUD_WDT_AUD_PCLK + 1)
#define CLKS_NR_FSYS			(CLK_GOUT_FSYS_UFS_EMBD_FMP_CLK + 1)
#define CLKS_NR_G2D			(CLK_GOUT_G2D_SYSREG_PCLK + 1)
#define CLKS_NR_G3D			(CLK_GOUT_G3D_SYSREG_PCLK + 1)
#define CLKS_NR_ISP			(CLK_GOUT_ISP_SYSREG_PCLK + 1)
#define CLKS_NR_MFC			(CLK_GOUT_MFC_WFD_ACLK + 1)
#define CLKS_NR_PERI			(CLK_GOUT_PERI_WDT_CLUSTER1_PCLK + 1)
#define CLKS_NR_USB			(CLK_GOUT_USB_USB30DRD_REF_CLK + 1)

/* ---- CMU_TOP ------------------------------------------------------------- */

/* Register Offset definitions for CMU_TOP (0x12100000) */
#define PLL_LOCKTIME_PLL_MMC			0x0000
#define PLL_LOCKTIME_PLL_SHARED0		0x0004
#define PLL_LOCKTIME_PLL_SHARED1		0x0008
#define PLL_CON0_PLL_MMC			0x0100
#define PLL_CON0_PLL_SHARED0			0x0120
#define PLL_CON0_PLL_SHARED1			0x0140
#define CLK_CON_MUX_MUX_CLKCMU_APM_BUS		0x1000
#define CLK_CON_MUX_MUX_CLKCMU_CAM_BUS		0x1004
#define CLK_CON_MUX_MUX_CLKCMU_CIS_CLK0		0x1008
#define CLK_CON_MUX_MUX_CLKCMU_CIS_CLK1		0x100c
#define CLK_CON_MUX_MUX_CLKCMU_CIS_CLK2		0x1010
#define CLK_CON_MUX_MUX_CLKCMU_CIS_CLK3		0x1014
#define CLK_CON_MUX_MUX_CLKCMU_CORE_BUS		0x1018
#define CLK_CON_MUX_MUX_CLKCMU_CORE_CCI		0x101c
#define CLK_CON_MUX_MUX_CLKCMU_CORE_G3D		0x1020
#define CLK_CON_MUX_MUX_CLKCMU_CPUCL0_DBG	0x1024
#define CLK_CON_MUX_MUX_CLKCMU_CPUCL0_SWITCH	0x1028
#define CLK_CON_MUX_MUX_CLKCMU_CPUCL1_SWITCH	0x102c
#define CLK_CON_MUX_MUX_CLKCMU_DISPAUD_AUD	0x1030
#define CLK_CON_MUX_MUX_CLKCMU_DISPAUD_CPU	0x1034
#define CLK_CON_MUX_MUX_CLKCMU_DISPAUD_DISP	0x1038
#define CLK_CON_MUX_MUX_CLKCMU_FSYS_BUS		0x103c
#define CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_CARD	0x1040
#define CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_EMBD	0x1044
#define CLK_CON_MUX_MUX_CLKCMU_FSYS_UFS_EMBD	0x1048
#define CLK_CON_MUX_MUX_CLKCMU_G2D_G2D		0x104c
#define CLK_CON_MUX_MUX_CLKCMU_G2D_MSCL		0x1050
#define CLK_CON_MUX_MUX_CLKCMU_G3D_SWITCH	0x1054
#define CLK_CON_MUX_MUX_CLKCMU_HPM		0x1058
#define CLK_CON_MUX_MUX_CLKCMU_ISP_BUS		0x105c
#define CLK_CON_MUX_MUX_CLKCMU_ISP_GDC		0x1060
#define CLK_CON_MUX_MUX_CLKCMU_ISP_VRA		0x1064
#define CLK_CON_MUX_MUX_CLKCMU_MFC_MFC		0x1068
#define CLK_CON_MUX_MUX_CLKCMU_MFC_WFD		0x106c
#define CLK_CON_MUX_MUX_CLKCMU_MIF_BUSP		0x1070
#define CLK_CON_MUX_MUX_CLKCMU_MIF_SWITCH	0x1074
#define CLK_CON_MUX_MUX_CLKCMU_PERI_BUS		0x1078
#define CLK_CON_MUX_MUX_CLKCMU_PERI_IP		0x107c
#define CLK_CON_MUX_MUX_CLKCMU_PERI_UART	0x1080
#define CLK_CON_MUX_MUX_CLKCMU_USB_BUS		0x1084
#define CLK_CON_MUX_MUX_CLKCMU_USB_DPGTC	0x1088
#define CLK_CON_MUX_MUX_CLKCMU_USB_USB30DRD	0x108c
#define CLK_CON_MUX_MUX_CLKCMU_VIPX1_BUS	0x1090
#define CLK_CON_MUX_MUX_CLKCMU_VIPX2_BUS	0x1094
#define CLK_CON_MUX_MUX_CLK_CMU_CMUREF		0x1098
#define CLK_CON_DIV_CLKCMU_APM_BUS		0x1808
#define CLK_CON_DIV_CLKCMU_CAM_BUS		0x180c
#define CLK_CON_DIV_CLKCMU_CIS_CLK0		0x1810
#define CLK_CON_DIV_CLKCMU_CIS_CLK1		0x1814
#define CLK_CON_DIV_CLKCMU_CIS_CLK2		0x1818
#define CLK_CON_DIV_CLKCMU_CIS_CLK3		0x181c
#define CLK_CON_DIV_CLKCMU_CORE_BUS		0x1820
#define CLK_CON_DIV_CLKCMU_CORE_CCI		0x1824
#define CLK_CON_DIV_CLKCMU_CORE_G3D		0x1828
#define CLK_CON_DIV_CLKCMU_CPUCL0_DBG		0x182c
#define CLK_CON_DIV_CLKCMU_CPUCL0_SWITCH	0x1830
#define CLK_CON_DIV_CLKCMU_CPUCL1_SWITCH	0x1834
#define CLK_CON_DIV_CLKCMU_DISPAUD_AUD		0x1838
#define CLK_CON_DIV_CLKCMU_DISPAUD_CPU		0x183c
#define CLK_CON_DIV_CLKCMU_DISPAUD_DISP		0x1840
#define CLK_CON_DIV_CLKCMU_FSYS_BUS		0x1844
#define CLK_CON_DIV_CLKCMU_FSYS_MMC_CARD	0x1848
#define CLK_CON_DIV_CLKCMU_FSYS_MMC_EMBD	0x184c
#define CLK_CON_DIV_CLKCMU_FSYS_UFS_EMBD	0x1850
#define CLK_CON_DIV_CLKCMU_G2D_G2D		0x1854
#define CLK_CON_DIV_CLKCMU_G2D_MSCL		0x1858
#define CLK_CON_DIV_CLKCMU_G3D_SWITCH		0x185c
#define CLK_CON_DIV_CLKCMU_HPM			0x1860
#define CLK_CON_DIV_CLKCMU_ISP_BUS		0x1864
#define CLK_CON_DIV_CLKCMU_ISP_GDC		0x1868
#define CLK_CON_DIV_CLKCMU_ISP_VRA		0x186c
#define CLK_CON_DIV_CLKCMU_MFC_MFC		0x1870
#define CLK_CON_DIV_CLKCMU_MFC_WFD		0x1874
#define CLK_CON_DIV_CLKCMU_MIF_BUSP		0x1878
#define CLK_CON_DIV_CLKCMU_PERI_BUS		0x1880
#define CLK_CON_DIV_CLKCMU_PERI_IP		0x1884
#define CLK_CON_DIV_CLKCMU_PERI_UART		0x1888
#define CLK_CON_DIV_CLKCMU_USB_BUS		0x188c
#define CLK_CON_DIV_CLKCMU_USB_DPGTC		0x1890
#define CLK_CON_DIV_CLKCMU_USB_USB30DRD		0x1894
#define CLK_CON_DIV_CLKCMU_VIPX1_BUS		0x1898
#define CLK_CON_DIV_CLKCMU_VIPX2_BUS		0x189c
#define CLK_CON_DIV_DIV_CLK_CMU_CMUREF		0x18a0
#define CLK_CON_DIV_PLL_MMC_DIV2		0x18a4
#define CLK_CON_DIV_PLL_SHARED0_DIV2		0x18a8
#define CLK_CON_DIV_PLL_SHARED0_DIV3		0x18ac
#define CLK_CON_DIV_PLL_SHARED0_DIV4		0x18b0
#define CLK_CON_DIV_PLL_SHARED1_DIV2		0x18b4
#define CLK_CON_DIV_PLL_SHARED1_DIV3		0x18b8
#define CLK_CON_DIV_PLL_SHARED1_DIV4		0x18bc
#define CLK_CON_GAT_CLKCMU_MIF_SWITCH		0x2000
#define CLK_CON_GAT_CLK_BLK_CMU_UID_OTP_CLK	0x2004
#define CLK_CON_GAT_GATE_CLKCMU_APM_BUS		0x2008
#define CLK_CON_GAT_GATE_CLKCMU_CAM_BUS		0x200c
#define CLK_CON_GAT_GATE_CLKCMU_CIS_CLK0	0x2010
#define CLK_CON_GAT_GATE_CLKCMU_CIS_CLK1	0x2014
#define CLK_CON_GAT_GATE_CLKCMU_CIS_CLK2	0x2018
#define CLK_CON_GAT_GATE_CLKCMU_CIS_CLK3	0x201c
#define CLK_CON_GAT_GATE_CLKCMU_CORE_BUS	0x2020
#define CLK_CON_GAT_GATE_CLKCMU_CORE_CCI	0x2024
#define CLK_CON_GAT_GATE_CLKCMU_CORE_G3D	0x2028
#define CLK_CON_GAT_GATE_CLKCMU_CPUCL0_DBG	0x202c
#define CLK_CON_GAT_GATE_CLKCMU_CPUCL0_SWITCH	0x2030
#define CLK_CON_GAT_GATE_CLKCMU_CPUCL1_SWITCH	0x2034
#define CLK_CON_GAT_GATE_CLKCMU_DISPAUD_AUD	0x2038
#define CLK_CON_GAT_GATE_CLKCMU_DISPAUD_CPU	0x203c
#define CLK_CON_GAT_GATE_CLKCMU_DISPAUD_DISP	0x2040
#define CLK_CON_GAT_GATE_CLKCMU_FSYS_BUS	0x2044
#define CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_CARD	0x2048
#define CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_EMBD	0x204c
#define CLK_CON_GAT_GATE_CLKCMU_FSYS_UFS_EMBD	0x2050
#define CLK_CON_GAT_GATE_CLKCMU_G2D_G2D		0x2054
#define CLK_CON_GAT_GATE_CLKCMU_G2D_MSCL	0x2058
#define CLK_CON_GAT_GATE_CLKCMU_G3D_SWITCH	0x205c
#define CLK_CON_GAT_GATE_CLKCMU_HPM		0x2060
#define CLK_CON_GAT_GATE_CLKCMU_ISP_BUS		0x2064
#define CLK_CON_GAT_GATE_CLKCMU_ISP_GDC		0x2068
#define CLK_CON_GAT_GATE_CLKCMU_ISP_VRA		0x206c
#define CLK_CON_GAT_GATE_CLKCMU_MFC_MFC		0x2070
#define CLK_CON_GAT_GATE_CLKCMU_MFC_WFD		0x2074
#define CLK_CON_GAT_GATE_CLKCMU_MIF_BUSP	0x2078
#define CLK_CON_GAT_GATE_CLKCMU_PERI_BUS	0x2084
#define CLK_CON_GAT_GATE_CLKCMU_PERI_IP		0x2088
#define CLK_CON_GAT_GATE_CLKCMU_PERI_UART	0x208c
#define CLK_CON_GAT_GATE_CLKCMU_USB_BUS		0x2090
#define CLK_CON_GAT_GATE_CLKCMU_USB_DPGTC	0x2094
#define CLK_CON_GAT_GATE_CLKCMU_USB_USB30DRD	0x2098
#define CLK_CON_GAT_GATE_CLKCMU_VIPX1_BUS	0x209c
#define CLK_CON_GAT_GATE_CLKCMU_VIPX2_BUS	0x20a0

static const unsigned long top_clk_regs[] __initconst = {
	PLL_LOCKTIME_PLL_MMC,
	PLL_LOCKTIME_PLL_SHARED0,
	PLL_LOCKTIME_PLL_SHARED1,
	PLL_CON0_PLL_MMC,
	PLL_CON0_PLL_SHARED0,
	PLL_CON0_PLL_SHARED1,
	CLK_CON_MUX_MUX_CLKCMU_APM_BUS,
	CLK_CON_MUX_MUX_CLKCMU_CAM_BUS,
	CLK_CON_MUX_MUX_CLKCMU_CIS_CLK0,
	CLK_CON_MUX_MUX_CLKCMU_CIS_CLK1,
	CLK_CON_MUX_MUX_CLKCMU_CIS_CLK2,
	CLK_CON_MUX_MUX_CLKCMU_CIS_CLK3,
	CLK_CON_MUX_MUX_CLKCMU_CORE_BUS,
	CLK_CON_MUX_MUX_CLKCMU_CORE_CCI,
	CLK_CON_MUX_MUX_CLKCMU_CORE_G3D,
	CLK_CON_MUX_MUX_CLKCMU_CPUCL0_DBG,
	CLK_CON_MUX_MUX_CLKCMU_CPUCL0_SWITCH,
	CLK_CON_MUX_MUX_CLKCMU_CPUCL1_SWITCH,
	CLK_CON_MUX_MUX_CLKCMU_DISPAUD_AUD,
	CLK_CON_MUX_MUX_CLKCMU_DISPAUD_CPU,
	CLK_CON_MUX_MUX_CLKCMU_DISPAUD_DISP,
	CLK_CON_MUX_MUX_CLKCMU_FSYS_BUS,
	CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_CARD,
	CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_EMBD,
	CLK_CON_MUX_MUX_CLKCMU_FSYS_UFS_EMBD,
	CLK_CON_MUX_MUX_CLKCMU_G2D_G2D,
	CLK_CON_MUX_MUX_CLKCMU_G2D_MSCL,
	CLK_CON_MUX_MUX_CLKCMU_G3D_SWITCH,
	CLK_CON_MUX_MUX_CLKCMU_HPM,
	CLK_CON_MUX_MUX_CLKCMU_ISP_BUS,
	CLK_CON_MUX_MUX_CLKCMU_ISP_GDC,
	CLK_CON_MUX_MUX_CLKCMU_ISP_VRA,
	CLK_CON_MUX_MUX_CLKCMU_MFC_MFC,
	CLK_CON_MUX_MUX_CLKCMU_MFC_WFD,
	CLK_CON_MUX_MUX_CLKCMU_MIF_BUSP,
	CLK_CON_MUX_MUX_CLKCMU_MIF_SWITCH,
	CLK_CON_MUX_MUX_CLKCMU_PERI_BUS,
	CLK_CON_MUX_MUX_CLKCMU_PERI_IP,
	CLK_CON_MUX_MUX_CLKCMU_PERI_UART,
	CLK_CON_MUX_MUX_CLKCMU_USB_BUS,
	CLK_CON_MUX_MUX_CLKCMU_USB_DPGTC,
	CLK_CON_MUX_MUX_CLKCMU_USB_USB30DRD,
	CLK_CON_MUX_MUX_CLKCMU_VIPX1_BUS,
	CLK_CON_MUX_MUX_CLKCMU_VIPX2_BUS,
	CLK_CON_MUX_MUX_CLK_CMU_CMUREF,
	CLK_CON_DIV_CLKCMU_APM_BUS,
	CLK_CON_DIV_CLKCMU_CAM_BUS,
	CLK_CON_DIV_CLKCMU_CIS_CLK0,
	CLK_CON_DIV_CLKCMU_CIS_CLK1,
	CLK_CON_DIV_CLKCMU_CIS_CLK2,
	CLK_CON_DIV_CLKCMU_CIS_CLK3,
	CLK_CON_DIV_CLKCMU_CORE_BUS,
	CLK_CON_DIV_CLKCMU_CORE_CCI,
	CLK_CON_DIV_CLKCMU_CORE_G3D,
	CLK_CON_DIV_CLKCMU_CPUCL0_DBG,
	CLK_CON_DIV_CLKCMU_CPUCL0_SWITCH,
	CLK_CON_DIV_CLKCMU_CPUCL1_SWITCH,
	CLK_CON_DIV_CLKCMU_DISPAUD_AUD,
	CLK_CON_DIV_CLKCMU_DISPAUD_CPU,
	CLK_CON_DIV_CLKCMU_DISPAUD_DISP,
	CLK_CON_DIV_CLKCMU_FSYS_BUS,
	CLK_CON_DIV_CLKCMU_FSYS_MMC_CARD,
	CLK_CON_DIV_CLKCMU_FSYS_MMC_EMBD,
	CLK_CON_DIV_CLKCMU_FSYS_UFS_EMBD,
	CLK_CON_DIV_CLKCMU_G2D_G2D,
	CLK_CON_DIV_CLKCMU_G2D_MSCL,
	CLK_CON_DIV_CLKCMU_G3D_SWITCH,
	CLK_CON_DIV_CLKCMU_HPM,
	CLK_CON_DIV_CLKCMU_ISP_BUS,
	CLK_CON_DIV_CLKCMU_ISP_GDC,
	CLK_CON_DIV_CLKCMU_ISP_VRA,
	CLK_CON_DIV_CLKCMU_MFC_MFC,
	CLK_CON_DIV_CLKCMU_MFC_WFD,
	CLK_CON_DIV_CLKCMU_MIF_BUSP,
	CLK_CON_DIV_CLKCMU_PERI_BUS,
	CLK_CON_DIV_CLKCMU_PERI_IP,
	CLK_CON_DIV_CLKCMU_PERI_UART,
	CLK_CON_DIV_CLKCMU_USB_BUS,
	CLK_CON_DIV_CLKCMU_USB_DPGTC,
	CLK_CON_DIV_CLKCMU_USB_USB30DRD,
	CLK_CON_DIV_CLKCMU_VIPX1_BUS,
	CLK_CON_DIV_CLKCMU_VIPX2_BUS,
	CLK_CON_DIV_DIV_CLK_CMU_CMUREF,
	CLK_CON_DIV_PLL_MMC_DIV2,
	CLK_CON_DIV_PLL_SHARED0_DIV2,
	CLK_CON_DIV_PLL_SHARED0_DIV3,
	CLK_CON_DIV_PLL_SHARED0_DIV4,
	CLK_CON_DIV_PLL_SHARED1_DIV2,
	CLK_CON_DIV_PLL_SHARED1_DIV3,
	CLK_CON_DIV_PLL_SHARED1_DIV4,
	CLK_CON_GAT_CLKCMU_MIF_SWITCH,
	CLK_CON_GAT_CLK_BLK_CMU_UID_OTP_CLK,
	CLK_CON_GAT_GATE_CLKCMU_APM_BUS,
	CLK_CON_GAT_GATE_CLKCMU_CAM_BUS,
	CLK_CON_GAT_GATE_CLKCMU_CIS_CLK0,
	CLK_CON_GAT_GATE_CLKCMU_CIS_CLK1,
	CLK_CON_GAT_GATE_CLKCMU_CIS_CLK2,
	CLK_CON_GAT_GATE_CLKCMU_CIS_CLK3,
	CLK_CON_GAT_GATE_CLKCMU_CORE_BUS,
	CLK_CON_GAT_GATE_CLKCMU_CORE_CCI,
	CLK_CON_GAT_GATE_CLKCMU_CORE_G3D,
	CLK_CON_GAT_GATE_CLKCMU_CPUCL0_DBG,
	CLK_CON_GAT_GATE_CLKCMU_CPUCL0_SWITCH,
	CLK_CON_GAT_GATE_CLKCMU_CPUCL1_SWITCH,
	CLK_CON_GAT_GATE_CLKCMU_DISPAUD_AUD,
	CLK_CON_GAT_GATE_CLKCMU_DISPAUD_CPU,
	CLK_CON_GAT_GATE_CLKCMU_DISPAUD_DISP,
	CLK_CON_GAT_GATE_CLKCMU_FSYS_BUS,
	CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_CARD,
	CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_EMBD,
	CLK_CON_GAT_GATE_CLKCMU_FSYS_UFS_EMBD,
	CLK_CON_GAT_GATE_CLKCMU_G2D_G2D,
	CLK_CON_GAT_GATE_CLKCMU_G2D_MSCL,
	CLK_CON_GAT_GATE_CLKCMU_G3D_SWITCH,
	CLK_CON_GAT_GATE_CLKCMU_HPM,
	CLK_CON_GAT_GATE_CLKCMU_ISP_BUS,
	CLK_CON_GAT_GATE_CLKCMU_ISP_GDC,
	CLK_CON_GAT_GATE_CLKCMU_ISP_VRA,
	CLK_CON_GAT_GATE_CLKCMU_MFC_MFC,
	CLK_CON_GAT_GATE_CLKCMU_MFC_WFD,
	CLK_CON_GAT_GATE_CLKCMU_MIF_BUSP,
	CLK_CON_GAT_GATE_CLKCMU_PERI_BUS,
	CLK_CON_GAT_GATE_CLKCMU_PERI_IP,
	CLK_CON_GAT_GATE_CLKCMU_PERI_UART,
	CLK_CON_GAT_GATE_CLKCMU_USB_BUS,
	CLK_CON_GAT_GATE_CLKCMU_USB_DPGTC,
	CLK_CON_GAT_GATE_CLKCMU_USB_USB30DRD,
	CLK_CON_GAT_GATE_CLKCMU_VIPX1_BUS,
	CLK_CON_GAT_GATE_CLKCMU_VIPX2_BUS,
};

static const struct samsung_pll_clock top_pll_clks[] __initconst = {
	PLL(pll_1051x, CLK_FOUT_SHARED0_PLL, "fout_shared0_pll", "oscclk",
	    PLL_LOCKTIME_PLL_SHARED0, PLL_CON0_PLL_SHARED0, NULL),
	PLL(pll_1051x, CLK_FOUT_SHARED1_PLL, "fout_shared1_pll", "oscclk",
	    PLL_LOCKTIME_PLL_SHARED1, PLL_CON0_PLL_SHARED1, NULL),
	PLL(pll_1061x, CLK_FOUT_MMC_PLL, "fout_mmc_pll", "oscclk",
	    PLL_LOCKTIME_PLL_MMC, PLL_CON0_PLL_MMC, NULL),
};

/* List of parent clocks for Muxes in CMU_TOP */
PNAME(mout_shared0_pll_p)	= { "oscclk", "fout_shared0_pll" };
PNAME(mout_shared1_pll_p)	= { "oscclk", "fout_shared1_pll" };
PNAME(mout_mmc_pll_p)		= { "oscclk", "fout_mmc_pll" };

PNAME(mout_shared0_1_div4_p)	= { "dout_shared0_div4", "dout_shared1_div4" };
PNAME(mout_shared0_1_div2_p)	= { "dout_shared0_div2", "dout_shared1_div2" };
PNAME(mout_cis_clk_p)		= { "oscclk", "dout_shared0_div4" };
PNAME(mout_peri_ip_p)		= { "oscclk", "dout_shared0_div4",
				    "dout_shared1_div4", "oscclk" };
PNAME(mout_shared_div3_4_p)	= { "dout_shared0_div3", "dout_shared1_div3",
				    "dout_shared0_div4", "dout_shared1_div4" };
PNAME(mout_shared_div2_3_4_p)	= { "dout_shared1_div2", "dout_shared0_div3",
				    "dout_shared1_div3", "dout_shared0_div4" };
PNAME(mout_shared_div2_3_p)	= { "dout_shared0_div2", "dout_shared1_div2",
				    "dout_shared0_div3", "dout_shared1_div3" };
PNAME(mout_core_cci_g3d_p)	= { "dout_shared0_div2", "dout_shared1_div2",
				    "dout_shared0_div3", "dout_mmc_div2" };
PNAME(mout_core_bus_p)		= { "dout_shared1_div2", "dout_shared0_div3",
				    "dout_shared0_div4", "dout_mmc_div2" };
PNAME(mout_mif_busp_p)		= { "dout_shared0_div4", "dout_shared1_div4",
				    "dout_mmc_div2", "oscclk" };
PNAME(mout_fsys_mmc_p)		= { "oscclk", "dout_shared0_div2",
				    "dout_shared1_div2", "dout_shared0_div3",
				    "dout_shared1_div3", "mout_mmc_pll",
				    "oscclk", "oscclk" };
PNAME(mout_dispaud_cpu_p)	= { "mout_shared1_pll", "dout_shared0_div2",
				    "dout_shared1_div2", "dout_shared0_div3",
				    "dout_shared1_div3", "mout_mmc_pll",
				    "oscclk", "oscclk" };
PNAME(mout_mif_switch_p)	= { "mout_shared0_pll", "mout_shared1_pll",
				    "dout_shared0_div2", "mout_mmc_pll",
				    "dout_shared0_div3", "dout_shared1_div3",
				    "dout_shared0_div4", "dout_shared1_div4" };
PNAME(mout_hpm_p)		= { "oscclk", "dout_shared0_div2",
				    "dout_shared1_div2", "dout_shared0_div3",
				    "dout_mmc_div2", "oscclk",
				    "oscclk", "oscclk" };

static const struct samsung_mux_clock top_mux_clks[] __initconst = {
	MUX_F(CLK_MOUT_SHARED0_PLL, "mout_shared0_pll", mout_shared0_pll_p,
	      PLL_CON0_PLL_SHARED0, 4, 1, CLK_SET_RATE_PARENT, 0),
	MUX_F(CLK_MOUT_SHARED1_PLL, "mout_shared1_pll", mout_shared1_pll_p,
	      PLL_CON0_PLL_SHARED1, 4, 1, CLK_SET_RATE_PARENT, 0),
	MUX_F(CLK_MOUT_MMC_PLL, "mout_mmc_pll", mout_mmc_pll_p,
	      PLL_CON0_PLL_MMC, 4, 1, CLK_SET_RATE_PARENT, 0),

	MUX(CLK_MOUT_APM_BUS, "mout_apm_bus", mout_shared0_1_div4_p,
	    CLK_CON_MUX_MUX_CLKCMU_APM_BUS, 0, 1),
	MUX(CLK_MOUT_CAM_BUS, "mout_cam_bus", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_CAM_BUS, 0, 2),
	MUX(CLK_MOUT_CIS_CLK0, "mout_cis_clk0", mout_cis_clk_p,
	    CLK_CON_MUX_MUX_CLKCMU_CIS_CLK0, 0, 1),
	MUX(CLK_MOUT_CIS_CLK1, "mout_cis_clk1", mout_cis_clk_p,
	    CLK_CON_MUX_MUX_CLKCMU_CIS_CLK1, 0, 1),
	MUX(CLK_MOUT_CIS_CLK2, "mout_cis_clk2", mout_cis_clk_p,
	    CLK_CON_MUX_MUX_CLKCMU_CIS_CLK2, 0, 1),
	MUX(CLK_MOUT_CIS_CLK3, "mout_cis_clk3", mout_cis_clk_p,
	    CLK_CON_MUX_MUX_CLKCMU_CIS_CLK3, 0, 1),
	MUX(CLK_MOUT_CORE_BUS, "mout_core_bus", mout_core_bus_p,
	    CLK_CON_MUX_MUX_CLKCMU_CORE_BUS, 0, 2),
	MUX(CLK_MOUT_CORE_CCI, "mout_core_cci", mout_core_cci_g3d_p,
	    CLK_CON_MUX_MUX_CLKCMU_CORE_CCI, 0, 2),
	MUX(CLK_MOUT_CORE_G3D, "mout_core_g3d", mout_core_cci_g3d_p,
	    CLK_CON_MUX_MUX_CLKCMU_CORE_G3D, 0, 2),
	MUX(CLK_MOUT_CPUCL0_DBG, "mout_cpucl0_dbg", mout_shared0_1_div4_p,
	    CLK_CON_MUX_MUX_CLKCMU_CPUCL0_DBG, 0, 1),
	MUX(CLK_MOUT_CPUCL0_SWITCH, "mout_cpucl0_switch", mout_shared_div2_3_p,
	    CLK_CON_MUX_MUX_CLKCMU_CPUCL0_SWITCH, 0, 2),
	MUX(CLK_MOUT_CPUCL1_SWITCH, "mout_cpucl1_switch", mout_shared_div2_3_p,
	    CLK_CON_MUX_MUX_CLKCMU_CPUCL1_SWITCH, 0, 2),
	MUX(CLK_MOUT_DISPAUD_AUD, "mout_dispaud_aud", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_DISPAUD_AUD, 0, 2),
	MUX(CLK_MOUT_DISPAUD_CPU, "mout_dispaud_cpu", mout_dispaud_cpu_p,
	    CLK_CON_MUX_MUX_CLKCMU_DISPAUD_CPU, 0, 3),
	MUX(CLK_MOUT_DISPAUD_DISP, "mout_dispaud_disp", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_DISPAUD_DISP, 0, 2),
	MUX(CLK_MOUT_FSYS_BUS, "mout_fsys_bus", mout_shared0_1_div2_p,
	    CLK_CON_MUX_MUX_CLKCMU_FSYS_BUS, 0, 1),
	MUX(CLK_MOUT_FSYS_MMC_CARD, "mout_fsys_mmc_card", mout_fsys_mmc_p,
	    CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_CARD, 0, 3),
	MUX(CLK_MOUT_FSYS_MMC_EMBD, "mout_fsys_mmc_embd", mout_fsys_mmc_p,
	    CLK_CON_MUX_MUX_CLKCMU_FSYS_MMC_EMBD, 0, 3),
	MUX(CLK_MOUT_FSYS_UFS_EMBD, "mout_fsys_ufs_embd", mout_peri_ip_p,
	    CLK_CON_MUX_MUX_CLKCMU_FSYS_UFS_EMBD, 0, 2),
	MUX(CLK_MOUT_G2D_G2D, "mout_g2d_g2d", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_G2D_G2D, 0, 2),
	MUX(CLK_MOUT_G2D_MSCL, "mout_g2d_mscl", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_G2D_MSCL, 0, 2),
	MUX(CLK_MOUT_G3D_SWITCH, "mout_g3d_switch", mout_shared_div2_3_p,
	    CLK_CON_MUX_MUX_CLKCMU_G3D_SWITCH, 0, 2),
	MUX(CLK_MOUT_HPM, "mout_hpm", mout_hpm_p,
	    CLK_CON_MUX_MUX_CLKCMU_HPM, 0, 3),
	MUX(CLK_MOUT_ISP_BUS, "mout_isp_bus", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_ISP_BUS, 0, 2),
	MUX(CLK_MOUT_ISP_GDC, "mout_isp_gdc", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_ISP_GDC, 0, 2),
	MUX(CLK_MOUT_ISP_VRA, "mout_isp_vra", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_ISP_VRA, 0, 2),
	MUX(CLK_MOUT_MFC_MFC, "mout_mfc_mfc", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_MFC_MFC, 0, 2),
	MUX(CLK_MOUT_MFC_WFD, "mout_mfc_wfd", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_MFC_WFD, 0, 2),
	MUX(CLK_MOUT_MIF_BUSP, "mout_mif_busp", mout_mif_busp_p,
	    CLK_CON_MUX_MUX_CLKCMU_MIF_BUSP, 0, 2),
	MUX(CLK_MOUT_MIF_SWITCH, "mout_mif_switch", mout_mif_switch_p,
	    CLK_CON_MUX_MUX_CLKCMU_MIF_SWITCH, 0, 3),
	MUX(CLK_MOUT_PERI_BUS, "mout_peri_bus", mout_shared0_1_div4_p,
	    CLK_CON_MUX_MUX_CLKCMU_PERI_BUS, 0, 1),
	MUX(CLK_MOUT_PERI_IP, "mout_peri_ip", mout_peri_ip_p,
	    CLK_CON_MUX_MUX_CLKCMU_PERI_IP, 0, 2),
	MUX(CLK_MOUT_PERI_UART, "mout_peri_uart", mout_peri_ip_p,
	    CLK_CON_MUX_MUX_CLKCMU_PERI_UART, 0, 2),
	MUX(CLK_MOUT_USB_BUS, "mout_usb_bus", mout_shared_div3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_USB_BUS, 0, 2),
	MUX(CLK_MOUT_USB_DPGTC, "mout_usb_dpgtc", mout_peri_ip_p,
	    CLK_CON_MUX_MUX_CLKCMU_USB_DPGTC, 0, 2),
	MUX(CLK_MOUT_USB_USB30DRD, "mout_usb_usb30drd", mout_peri_ip_p,
	    CLK_CON_MUX_MUX_CLKCMU_USB_USB30DRD, 0, 2),
	MUX(CLK_MOUT_VIPX1_BUS, "mout_vipx1_bus", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_VIPX1_BUS, 0, 2),
	MUX(CLK_MOUT_VIPX2_BUS, "mout_vipx2_bus", mout_shared_div2_3_4_p,
	    CLK_CON_MUX_MUX_CLKCMU_VIPX2_BUS, 0, 2),
	MUX(CLK_MOUT_CMU_CMUREF, "mout_cmu_cmuref", mout_shared0_1_div4_p,
	    CLK_CON_MUX_MUX_CLK_CMU_CMUREF, 0, 1),
};

static const struct samsung_div_clock top_div_clks[] __initconst = {
	DIV(CLK_DOUT_SHARED0_DIV2, "dout_shared0_div2", "mout_shared0_pll",
	    CLK_CON_DIV_PLL_SHARED0_DIV2, 0, 1),
	DIV(CLK_DOUT_SHARED0_DIV3, "dout_shared0_div3", "mout_shared0_pll",
	    CLK_CON_DIV_PLL_SHARED0_DIV3, 0, 2),
	DIV(CLK_DOUT_SHARED0_DIV4, "dout_shared0_div4", "dout_shared0_div2",
	    CLK_CON_DIV_PLL_SHARED0_DIV4, 0, 1),
	DIV(CLK_DOUT_SHARED1_DIV2, "dout_shared1_div2", "mout_shared1_pll",
	    CLK_CON_DIV_PLL_SHARED1_DIV2, 0, 1),
	DIV(CLK_DOUT_SHARED1_DIV3, "dout_shared1_div3", "mout_shared1_pll",
	    CLK_CON_DIV_PLL_SHARED1_DIV3, 0, 2),
	DIV(CLK_DOUT_SHARED1_DIV4, "dout_shared1_div4", "dout_shared1_div2",
	    CLK_CON_DIV_PLL_SHARED1_DIV4, 0, 1),
	DIV(CLK_DOUT_MMC_DIV2, "dout_mmc_div2", "mout_mmc_pll",
	    CLK_CON_DIV_PLL_MMC_DIV2, 0, 1),

	DIV(CLK_DOUT_APM_BUS, "dout_apm_bus", "gout_apm_bus",
	    CLK_CON_DIV_CLKCMU_APM_BUS, 0, 3),
	DIV(CLK_DOUT_CAM_BUS, "dout_cam_bus", "gout_cam_bus",
	    CLK_CON_DIV_CLKCMU_CAM_BUS, 0, 4),
	DIV_F(CLK_DOUT_CIS_CLK0, "dout_cis_clk0", "gout_cis_clk0",
	      CLK_CON_DIV_CLKCMU_CIS_CLK0, 0, 5, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_CIS_CLK1, "dout_cis_clk1", "gout_cis_clk1",
	      CLK_CON_DIV_CLKCMU_CIS_CLK1, 0, 5, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_CIS_CLK2, "dout_cis_clk2", "gout_cis_clk2",
	      CLK_CON_DIV_CLKCMU_CIS_CLK2, 0, 5, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_CIS_CLK3, "dout_cis_clk3", "gout_cis_clk3",
	      CLK_CON_DIV_CLKCMU_CIS_CLK3, 0, 5, CLK_SET_RATE_PARENT, 0),
	DIV(CLK_DOUT_CORE_BUS, "dout_core_bus", "gout_core_bus",
	    CLK_CON_DIV_CLKCMU_CORE_BUS, 0, 4),
	DIV(CLK_DOUT_CORE_CCI, "dout_core_cci", "gout_core_cci",
	    CLK_CON_DIV_CLKCMU_CORE_CCI, 0, 4),
	DIV(CLK_DOUT_CORE_G3D, "dout_core_g3d", "gout_core_g3d",
	    CLK_CON_DIV_CLKCMU_CORE_G3D, 0, 4),
	DIV(CLK_DOUT_CPUCL0_DBG, "dout_cpucl0_dbg", "gout_cpucl0_dbg",
	    CLK_CON_DIV_CLKCMU_CPUCL0_DBG, 0, 3),
	DIV(CLK_DOUT_CPUCL0_SWITCH, "dout_cpucl0_switch", "gout_cpucl0_switch",
	    CLK_CON_DIV_CLKCMU_CPUCL0_SWITCH, 0, 3),
	DIV(CLK_DOUT_CPUCL1_SWITCH, "dout_cpucl1_switch", "gout_cpucl1_switch",
	    CLK_CON_DIV_CLKCMU_CPUCL1_SWITCH, 0, 3),
	DIV_F(CLK_DOUT_DISPAUD_AUD, "dout_dispaud_aud", "gout_dispaud_aud",
	      CLK_CON_DIV_CLKCMU_DISPAUD_AUD, 0, 4, CLK_SET_RATE_PARENT, 0),
	DIV(CLK_DOUT_DISPAUD_CPU, "dout_dispaud_cpu", "gout_dispaud_cpu",
	    CLK_CON_DIV_CLKCMU_DISPAUD_CPU, 0, 4),
	DIV(CLK_DOUT_DISPAUD_DISP, "dout_dispaud_disp", "gout_dispaud_disp",
	    CLK_CON_DIV_CLKCMU_DISPAUD_DISP, 0, 4),
	DIV(CLK_DOUT_FSYS_BUS, "dout_fsys_bus", "gout_fsys_bus",
	    CLK_CON_DIV_CLKCMU_FSYS_BUS, 0, 4),
	DIV_F(CLK_DOUT_FSYS_MMC_CARD, "dout_fsys_mmc_card",
	      "gout_fsys_mmc_card", CLK_CON_DIV_CLKCMU_FSYS_MMC_CARD, 0, 9,
	      CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_FSYS_MMC_EMBD, "dout_fsys_mmc_embd",
	      "gout_fsys_mmc_embd", CLK_CON_DIV_CLKCMU_FSYS_MMC_EMBD, 0, 9,
	      CLK_SET_RATE_PARENT, 0),
	DIV(CLK_DOUT_FSYS_UFS_EMBD, "dout_fsys_ufs_embd", "gout_fsys_ufs_embd",
	    CLK_CON_DIV_CLKCMU_FSYS_UFS_EMBD, 0, 4),
	DIV(CLK_DOUT_G2D_G2D, "dout_g2d_g2d", "gout_g2d_g2d",
	    CLK_CON_DIV_CLKCMU_G2D_G2D, 0, 4),
	DIV(CLK_DOUT_G2D_MSCL, "dout_g2d_mscl", "gout_g2d_mscl",
	    CLK_CON_DIV_CLKCMU_G2D_MSCL, 0, 4),
	DIV(CLK_DOUT_G3D_SWITCH, "dout_g3d_switch", "gout_g3d_switch",
	    CLK_CON_DIV_CLKCMU_G3D_SWITCH, 0, 3),
	DIV(CLK_DOUT_HPM, "dout_hpm", "gout_hpm",
	    CLK_CON_DIV_CLKCMU_HPM, 0, 2),
	DIV(CLK_DOUT_ISP_BUS, "dout_isp_bus", "gout_isp_bus",
	    CLK_CON_DIV_CLKCMU_ISP_BUS, 0, 4),
	DIV(CLK_DOUT_ISP_GDC, "dout_isp_gdc", "gout_isp_gdc",
	    CLK_CON_DIV_CLKCMU_ISP_GDC, 0, 4),
	DIV(CLK_DOUT_ISP_VRA, "dout_isp_vra", "gout_isp_vra",
	    CLK_CON_DIV_CLKCMU_ISP_VRA, 0, 4),
	DIV(CLK_DOUT_MFC_MFC, "dout_mfc_mfc", "gout_mfc_mfc",
	    CLK_CON_DIV_CLKCMU_MFC_MFC, 0, 4),
	DIV(CLK_DOUT_MFC_WFD, "dout_mfc_wfd", "gout_mfc_wfd",
	    CLK_CON_DIV_CLKCMU_MFC_WFD, 0, 4),
	DIV(CLK_DOUT_MIF_BUSP, "dout_mif_busp", "gout_mif_busp",
	    CLK_CON_DIV_CLKCMU_MIF_BUSP, 0, 3),
	DIV(CLK_DOUT_PERI_BUS, "dout_peri_bus", "gout_peri_bus",
	    CLK_CON_DIV_CLKCMU_PERI_BUS, 0, 4),
	DIV_F(CLK_DOUT_PERI_IP, "dout_peri_ip", "gout_peri_ip",
	      CLK_CON_DIV_CLKCMU_PERI_IP, 0, 4, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_UART, "dout_peri_uart", "gout_peri_uart",
	      CLK_CON_DIV_CLKCMU_PERI_UART, 0, 4, CLK_SET_RATE_PARENT, 0),
	DIV(CLK_DOUT_USB_BUS, "dout_usb_bus", "gout_usb_bus",
	    CLK_CON_DIV_CLKCMU_USB_BUS, 0, 4),
	DIV(CLK_DOUT_USB_DPGTC, "dout_usb_dpgtc", "gout_usb_dpgtc",
	    CLK_CON_DIV_CLKCMU_USB_DPGTC, 0, 4),
	DIV_F(CLK_DOUT_USB_USB30DRD, "dout_usb_usb30drd", "gout_usb_usb30drd",
	      CLK_CON_DIV_CLKCMU_USB_USB30DRD, 0, 4, CLK_SET_RATE_PARENT, 0),
	DIV(CLK_DOUT_VIPX1_BUS, "dout_vipx1_bus", "gout_vipx1_bus",
	    CLK_CON_DIV_CLKCMU_VIPX1_BUS, 0, 4),
	DIV(CLK_DOUT_VIPX2_BUS, "dout_vipx2_bus", "gout_vipx2_bus",
	    CLK_CON_DIV_CLKCMU_VIPX2_BUS, 0, 4),
	DIV(CLK_DOUT_CMU_CMUREF, "dout_cmu_cmuref", "mout_cmu_cmuref",
	    CLK_CON_DIV_DIV_CLK_CMU_CMUREF, 0, 2),
};

static const struct samsung_gate_clock top_gate_clks[] __initconst = {
	GATE(CLK_GOUT_APM_BUS, "gout_apm_bus", "mout_apm_bus",
	     CLK_CON_GAT_GATE_CLKCMU_APM_BUS, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CAM_BUS, "gout_cam_bus", "mout_cam_bus",
	     CLK_CON_GAT_GATE_CLKCMU_CAM_BUS, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_CIS_CLK0, "gout_cis_clk0", "mout_cis_clk0",
	     CLK_CON_GAT_GATE_CLKCMU_CIS_CLK0, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_CIS_CLK1, "gout_cis_clk1", "mout_cis_clk1",
	     CLK_CON_GAT_GATE_CLKCMU_CIS_CLK1, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_CIS_CLK2, "gout_cis_clk2", "mout_cis_clk2",
	     CLK_CON_GAT_GATE_CLKCMU_CIS_CLK2, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_CIS_CLK3, "gout_cis_clk3", "mout_cis_clk3",
	     CLK_CON_GAT_GATE_CLKCMU_CIS_CLK3, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_CORE_BUS, "gout_core_bus", "mout_core_bus",
	     CLK_CON_GAT_GATE_CLKCMU_CORE_BUS, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_CCI, "gout_core_cci", "mout_core_cci",
	     CLK_CON_GAT_GATE_CLKCMU_CORE_CCI, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_G3D, "gout_core_g3d", "mout_core_g3d",
	     CLK_CON_GAT_GATE_CLKCMU_CORE_G3D, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CPUCL0_DBG, "gout_cpucl0_dbg", "mout_cpucl0_dbg",
	     CLK_CON_GAT_GATE_CLKCMU_CPUCL0_DBG, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CPUCL0_SWITCH, "gout_cpucl0_switch", "mout_cpucl0_switch",
	     CLK_CON_GAT_GATE_CLKCMU_CPUCL0_SWITCH, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CPUCL1_SWITCH, "gout_cpucl1_switch", "mout_cpucl1_switch",
	     CLK_CON_GAT_GATE_CLKCMU_CPUCL1_SWITCH, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_DISPAUD_AUD, "gout_dispaud_aud", "mout_dispaud_aud",
	     CLK_CON_GAT_GATE_CLKCMU_DISPAUD_AUD, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_DISPAUD_CPU, "gout_dispaud_cpu", "mout_dispaud_cpu",
	     CLK_CON_GAT_GATE_CLKCMU_DISPAUD_CPU, 21, 0, 0),
	GATE(CLK_GOUT_DISPAUD_DISP, "gout_dispaud_disp", "mout_dispaud_disp",
	     CLK_CON_GAT_GATE_CLKCMU_DISPAUD_DISP, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_FSYS_BUS, "gout_fsys_bus", "mout_fsys_bus",
	     CLK_CON_GAT_GATE_CLKCMU_FSYS_BUS, 21, 0, 0),
	GATE(CLK_GOUT_FSYS_MMC_CARD, "gout_fsys_mmc_card", "mout_fsys_mmc_card",
	     CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_CARD, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_FSYS_MMC_EMBD, "gout_fsys_mmc_embd", "mout_fsys_mmc_embd",
	     CLK_CON_GAT_GATE_CLKCMU_FSYS_MMC_EMBD, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_FSYS_UFS_EMBD, "gout_fsys_ufs_embd", "mout_fsys_ufs_embd",
	     CLK_CON_GAT_GATE_CLKCMU_FSYS_UFS_EMBD, 21, 0, 0),
	GATE(CLK_GOUT_G2D_G2D, "gout_g2d_g2d", "mout_g2d_g2d",
	     CLK_CON_GAT_GATE_CLKCMU_G2D_G2D, 21, 0, 0),
	GATE(CLK_GOUT_G2D_MSCL, "gout_g2d_mscl", "mout_g2d_mscl",
	     CLK_CON_GAT_GATE_CLKCMU_G2D_MSCL, 21, 0, 0),
	GATE(CLK_GOUT_G3D_SWITCH, "gout_g3d_switch", "mout_g3d_switch",
	     CLK_CON_GAT_GATE_CLKCMU_G3D_SWITCH, 21, 0, 0),
	GATE(CLK_GOUT_HPM, "gout_hpm", "mout_hpm",
	     CLK_CON_GAT_GATE_CLKCMU_HPM, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_ISP_BUS, "gout_isp_bus", "mout_isp_bus",
	     CLK_CON_GAT_GATE_CLKCMU_ISP_BUS, 21, 0, 0),
	GATE(CLK_GOUT_ISP_GDC, "gout_isp_gdc", "mout_isp_gdc",
	     CLK_CON_GAT_GATE_CLKCMU_ISP_GDC, 21, 0, 0),
	GATE(CLK_GOUT_ISP_VRA, "gout_isp_vra", "mout_isp_vra",
	     CLK_CON_GAT_GATE_CLKCMU_ISP_VRA, 21, 0, 0),
	GATE(CLK_GOUT_MFC_MFC, "gout_mfc_mfc", "mout_mfc_mfc",
	     CLK_CON_GAT_GATE_CLKCMU_MFC_MFC, 21, 0, 0),
	GATE(CLK_GOUT_MFC_WFD, "gout_mfc_wfd", "mout_mfc_wfd",
	     CLK_CON_GAT_GATE_CLKCMU_MFC_WFD, 21, 0, 0),
	GATE(CLK_GOUT_MIF_BUSP, "gout_mif_busp", "mout_mif_busp",
	     CLK_CON_GAT_GATE_CLKCMU_MIF_BUSP, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_MIF_SWITCH, "gout_mif_switch", "mout_mif_switch",
	     CLK_CON_GAT_CLKCMU_MIF_SWITCH, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_PERI_BUS, "gout_peri_bus", "mout_peri_bus",
	     CLK_CON_GAT_GATE_CLKCMU_PERI_BUS, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_PERI_IP, "gout_peri_ip", "mout_peri_ip",
	     CLK_CON_GAT_GATE_CLKCMU_PERI_IP, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_UART, "gout_peri_uart", "mout_peri_uart",
	     CLK_CON_GAT_GATE_CLKCMU_PERI_UART, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_USB_BUS, "gout_usb_bus", "mout_usb_bus",
	     CLK_CON_GAT_GATE_CLKCMU_USB_BUS, 21, 0, 0),
	GATE(CLK_GOUT_USB_DPGTC, "gout_usb_dpgtc", "mout_usb_dpgtc",
	     CLK_CON_GAT_GATE_CLKCMU_USB_DPGTC, 21, 0, 0),
	GATE(CLK_GOUT_USB_USB30DRD, "gout_usb_usb30drd", "mout_usb_usb30drd",
	     CLK_CON_GAT_GATE_CLKCMU_USB_USB30DRD, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_VIPX1_BUS, "gout_vipx1_bus", "mout_vipx1_bus",
	     CLK_CON_GAT_GATE_CLKCMU_VIPX1_BUS, 21, 0, 0),
	GATE(CLK_GOUT_VIPX2_BUS, "gout_vipx2_bus", "mout_vipx2_bus",
	     CLK_CON_GAT_GATE_CLKCMU_VIPX2_BUS, 21, 0, 0),
	GATE(CLK_GOUT_OTP, "gout_otp", "oscclk",
	     CLK_CON_GAT_CLK_BLK_CMU_UID_OTP_CLK, 21, 0, 0),
};

static const struct samsung_cmu_info top_cmu_info __initconst = {
	.pll_clks		= top_pll_clks,
	.nr_pll_clks		= ARRAY_SIZE(top_pll_clks),
	.mux_clks		= top_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(top_mux_clks),
	.div_clks		= top_div_clks,
	.nr_div_clks		= ARRAY_SIZE(top_div_clks),
	.gate_clks		= top_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(top_gate_clks),
	.nr_clk_ids		= CLKS_NR_TOP,
	.clk_regs		= top_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(top_clk_regs),
};

static void __init exynos9610_cmu_top_init(struct device_node *np)
{
	exynos_arm64_register_cmu(NULL, np, &top_cmu_info);
}

CLK_OF_DECLARE(exynos9610_cmu_top, "samsung,exynos9610-cmu-top",
	       exynos9610_cmu_top_init);

/* ---- CMU_APM ------------------------------------------------------------- */

/* Register Offset definitions for CMU_APM (0x11800000) */
#define PLL_CON0_MUX_CLKCMU_APM_BUS_USER		0x0100
#define PLL_CON0_MUX_DLL_USER				0x0120
#define CLK_CON_MUX_MUX_CLKCMU_SHUB_BUS			0x1000
#define CLK_CON_MUX_MUX_CLK_APM_BUS			0x1004
#define CLK_CON_DIV_CLKCMU_SHUB_BUS			0x1800
#define CLK_CON_DIV_DIV_CLK_APM_BUS			0x1804
#define CLK_CON_GAT_CLKCMU_CMGP_BUS			0x2000
#define CLK_CON_GAT_CLK_BLK_APM_UID_APM_CMU_APM_PCLK	0x2004
#define CLK_CON_GAT_GATE_CLKCMU_SHUB_BUS		0x2010
#define CLK_CON_GAT_GOUT_APM_GPIO_ALIVE_PCLK		0x2014
#define CLK_CON_GAT_GOUT_APM_PMU_ALIVE_PCLK		0x2018
#define CLK_CON_GAT_GOUT_APM_RTC_PCLK			0x201c
#define CLK_CON_GAT_GOUT_APM_TOP_RTC_PCLK		0x2020
#define CLK_CON_GAT_GOUT_APM_GREBE_HCLK			0x2024
#define CLK_CON_GAT_GOUT_APM_INTMEM_ACLK		0x2028
#define CLK_CON_GAT_GOUT_APM_INTMEM_PCLK		0x202c
#define CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_PCLK		0x204c
#define CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_S_PCLK	0x2050
#define CLK_CON_GAT_GOUT_APM_MAILBOX_AP2GNSS_PCLK	0x2054
#define CLK_CON_GAT_GOUT_APM_MAILBOX_AP2SHUB_PCLK	0x2058
#define CLK_CON_GAT_GOUT_APM_MAILBOX_AP2WLBT_PCLK	0x205c
#define CLK_CON_GAT_GOUT_APM_MAILBOX_APM2AP_PCLK	0x2060
#define CLK_CON_GAT_GOUT_APM_MAILBOX_APM2CP_PCLK	0x2064
#define CLK_CON_GAT_GOUT_APM_MAILBOX_APM2GNSS_PCLK	0x2068
#define CLK_CON_GAT_GOUT_APM_MAILBOX_APM2SHUB_PCLK	0x206c
#define CLK_CON_GAT_GOUT_APM_MAILBOX_APM2WLBT_PCLK	0x2070
#define CLK_CON_GAT_GOUT_APM_MAILBOX_CP2GNSS_PCLK	0x2074
#define CLK_CON_GAT_GOUT_APM_MAILBOX_CP2SHUB_PCLK	0x2078
#define CLK_CON_GAT_GOUT_APM_MAILBOX_CP2WLBT_PCLK	0x207c
#define CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2GNSS_PCLK	0x2080
#define CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2WLBT_PCLK	0x2084
#define CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2ABOX_PCLK	0x2088
#define CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2GNSS_PCLK	0x208c
#define CLK_CON_GAT_GOUT_APM_PEM_CLK			0x2090
#define CLK_CON_GAT_GOUT_APM_SPEEDY_APM_PCLK		0x20a4
#define CLK_CON_GAT_GOUT_APM_SYSREG_APM_PCLK		0x20a8
#define CLK_CON_GAT_GOUT_APM_WDT_APM_PCLK		0x20ac

static const unsigned long apm_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_APM_BUS_USER,
	PLL_CON0_MUX_DLL_USER,
	CLK_CON_MUX_MUX_CLKCMU_SHUB_BUS,
	CLK_CON_MUX_MUX_CLK_APM_BUS,
	CLK_CON_DIV_CLKCMU_SHUB_BUS,
	CLK_CON_DIV_DIV_CLK_APM_BUS,
	CLK_CON_GAT_CLKCMU_CMGP_BUS,
	CLK_CON_GAT_CLK_BLK_APM_UID_APM_CMU_APM_PCLK,
	CLK_CON_GAT_GATE_CLKCMU_SHUB_BUS,
	CLK_CON_GAT_GOUT_APM_GPIO_ALIVE_PCLK,
	CLK_CON_GAT_GOUT_APM_PMU_ALIVE_PCLK,
	CLK_CON_GAT_GOUT_APM_RTC_PCLK,
	CLK_CON_GAT_GOUT_APM_TOP_RTC_PCLK,
	CLK_CON_GAT_GOUT_APM_GREBE_HCLK,
	CLK_CON_GAT_GOUT_APM_INTMEM_ACLK,
	CLK_CON_GAT_GOUT_APM_INTMEM_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_S_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_AP2GNSS_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_AP2SHUB_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_AP2WLBT_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_APM2AP_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_APM2CP_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_APM2GNSS_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_APM2SHUB_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_APM2WLBT_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_CP2GNSS_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_CP2SHUB_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_CP2WLBT_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2GNSS_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2WLBT_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2ABOX_PCLK,
	CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2GNSS_PCLK,
	CLK_CON_GAT_GOUT_APM_PEM_CLK,
	CLK_CON_GAT_GOUT_APM_SPEEDY_APM_PCLK,
	CLK_CON_GAT_GOUT_APM_SYSREG_APM_PCLK,
	CLK_CON_GAT_GOUT_APM_WDT_APM_PCLK,
};

/* List of parent clocks for Muxes in CMU_APM */
PNAME(mout_apm_bus_user_p)	= { "oscclk", "dout_apm_bus" };
PNAME(mout_apm_dll_user_p)	= { "oscclk", "oscclk" };
PNAME(mout_apm_bus_p)		= { "mout_apm_bus_user", "mout_apm_dll_user" };

static const struct samsung_mux_clock apm_mux_clks[] __initconst = {
	MUX(CLK_MOUT_APM_BUS_USER, "mout_apm_bus_user", mout_apm_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_APM_BUS_USER, 4, 1),
	MUX(CLK_MOUT_APM_DLL_USER, "mout_apm_dll_user", mout_apm_dll_user_p,
	    PLL_CON0_MUX_DLL_USER, 4, 1),
	MUX(CLK_MOUT_APM_BUS_CLK, "mout_apm_bus_clk", mout_apm_bus_p,
	    CLK_CON_MUX_MUX_CLK_APM_BUS, 0, 1),
	MUX(CLK_MOUT_APM_SHUB_BUS, "mout_apm_shub_bus", mout_apm_bus_p,
	    CLK_CON_MUX_MUX_CLKCMU_SHUB_BUS, 0, 1),
};

static const struct samsung_div_clock apm_div_clks[] __initconst = {
	DIV(CLK_DOUT_APM_BUS_CLK, "dout_apm_bus_clk", "mout_apm_bus_clk",
	    CLK_CON_DIV_DIV_CLK_APM_BUS, 0, 3),
	DIV(CLK_DOUT_APM_SHUB_BUS, "dout_apm_shub_bus", "gout_apm_shub_bus",
	    CLK_CON_DIV_CLKCMU_SHUB_BUS, 0, 3),
};

static const struct samsung_gate_clock apm_gate_clks[] __initconst = {
	GATE(CLK_GOUT_APM_CMU_APM_PCLK, "gout_apm_cmu_apm_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_CLK_BLK_APM_UID_APM_CMU_APM_PCLK,
	     21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_APM_CMGP_BUS, "gout_apm_cmgp_bus", "dout_apm_bus_clk",
	     CLK_CON_GAT_CLKCMU_CMGP_BUS, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_APM_SHUB_BUS, "gout_apm_shub_bus", "mout_apm_shub_bus",
	     CLK_CON_GAT_GATE_CLKCMU_SHUB_BUS, 21, 0, 0),
	GATE(CLK_GOUT_APM_GPIO_ALIVE_PCLK, "gout_apm_gpio_alive_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_GPIO_ALIVE_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_APM_PMU_ALIVE_PCLK, "gout_apm_pmu_alive_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_PMU_ALIVE_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_APM_RTC_PCLK, "gout_apm_rtc_pclk", "dout_apm_bus_clk",
	     CLK_CON_GAT_GOUT_APM_RTC_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_APM_TOP_RTC_PCLK, "gout_apm_top_rtc_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_TOP_RTC_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_APM_GREBE_HCLK, "gout_apm_grebe_hclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_GREBE_HCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_APM_INTMEM_ACLK, "gout_apm_intmem_aclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_INTMEM_ACLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_APM_INTMEM_PCLK, "gout_apm_intmem_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_INTMEM_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_APM_MAILBOX_AP2CP_PCLK, "gout_apm_mailbox_ap2cp_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_AP2CP_S_PCLK, "gout_apm_mailbox_ap2cp_s_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_AP2CP_S_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_AP2GNSS_PCLK, "gout_apm_mailbox_ap2gnss_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_AP2GNSS_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_AP2SHUB_PCLK, "gout_apm_mailbox_ap2shub_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_AP2SHUB_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_AP2WLBT_PCLK, "gout_apm_mailbox_ap2wlbt_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_AP2WLBT_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_APM2AP_PCLK, "gout_apm_mailbox_apm2ap_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_APM2AP_PCLK,
	     21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_APM_MAILBOX_APM2CP_PCLK, "gout_apm_mailbox_apm2cp_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_APM2CP_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_APM2GNSS_PCLK, "gout_apm_mailbox_apm2gnss_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_APM2GNSS_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_APM2SHUB_PCLK, "gout_apm_mailbox_apm2shub_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_APM2SHUB_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_APM2WLBT_PCLK, "gout_apm_mailbox_apm2wlbt_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_APM2WLBT_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_CP2GNSS_PCLK, "gout_apm_mailbox_cp2gnss_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_CP2GNSS_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_CP2SHUB_PCLK, "gout_apm_mailbox_cp2shub_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_CP2SHUB_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_CP2WLBT_PCLK, "gout_apm_mailbox_cp2wlbt_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_CP2WLBT_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_SHUB2GNSS_PCLK, "gout_apm_mailbox_shub2gnss_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2GNSS_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_SHUB2WLBT_PCLK, "gout_apm_mailbox_shub2wlbt_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_SHUB2WLBT_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_WLBT2ABOX_PCLK, "gout_apm_mailbox_wlbt2abox_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2ABOX_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_MAILBOX_WLBT2GNSS_PCLK, "gout_apm_mailbox_wlbt2gnss_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_MAILBOX_WLBT2GNSS_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_APM_PEM_CLK, "gout_apm_pem_clk", "dout_apm_bus_clk",
	     CLK_CON_GAT_GOUT_APM_PEM_CLK, 21, 0, 0),
	GATE(CLK_GOUT_APM_SPEEDY_APM_PCLK, "gout_apm_speedy_apm_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_SPEEDY_APM_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_APM_SYSREG_APM_PCLK, "gout_apm_sysreg_apm_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_SYSREG_APM_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_APM_WDT_APM_PCLK, "gout_apm_wdt_apm_pclk",
	     "dout_apm_bus_clk", CLK_CON_GAT_GOUT_APM_WDT_APM_PCLK, 21, 0, 0),
};

static const struct samsung_cmu_info apm_cmu_info __initconst = {
	.mux_clks		= apm_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(apm_mux_clks),
	.div_clks		= apm_div_clks,
	.nr_div_clks		= ARRAY_SIZE(apm_div_clks),
	.gate_clks		= apm_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(apm_gate_clks),
	.nr_clk_ids		= CLKS_NR_APM,
	.clk_regs		= apm_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(apm_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_CAM ------------------------------------------------------------- */

/* Register Offset definitions for CMU_CAM (0x14500000) */
#define PLL_CON0_MUX_CLKCMU_CAM_BUS_USER	0x0100
#define CLK_CON_DIV_DIV_CLK_CAM_BUSP		0x1800
#define CLK_CON_GAT_CLK_BLK_CAM_UID_CAM_PCLK	0x2000
#define CLK_CON_GAT_GOUT_CAM_3AA_ACLK		0x2014
#define CLK_CON_GAT_GOUT_CAM_CSIS0_ACLK		0x2018
#define CLK_CON_GAT_GOUT_CAM_CSIS1_ACLK		0x201c
#define CLK_CON_GAT_GOUT_CAM_CSIS2_ACLK		0x2020
#define CLK_CON_GAT_GOUT_CAM_CSIS3_ACLK		0x2024
#define CLK_CON_GAT_GOUT_CAM_DMA_ACLK		0x2028
#define CLK_CON_GAT_GOUT_CAM_PAFSTAT_CORE_ACLK	0x203c
#define CLK_CON_GAT_GOUT_CAM_RDMA_ACLK		0x2044
#define CLK_CON_GAT_GOUT_CAM_SMMU_CAM_ACLK	0x2048
#define CLK_CON_GAT_GOUT_CAM_SYSREG_CAM_PCLK	0x2070

static const unsigned long cam_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_CAM_BUS_USER,
	CLK_CON_DIV_DIV_CLK_CAM_BUSP,
	CLK_CON_GAT_CLK_BLK_CAM_UID_CAM_PCLK,
	CLK_CON_GAT_GOUT_CAM_3AA_ACLK,
	CLK_CON_GAT_GOUT_CAM_CSIS0_ACLK,
	CLK_CON_GAT_GOUT_CAM_CSIS1_ACLK,
	CLK_CON_GAT_GOUT_CAM_CSIS2_ACLK,
	CLK_CON_GAT_GOUT_CAM_CSIS3_ACLK,
	CLK_CON_GAT_GOUT_CAM_DMA_ACLK,
	CLK_CON_GAT_GOUT_CAM_PAFSTAT_CORE_ACLK,
	CLK_CON_GAT_GOUT_CAM_RDMA_ACLK,
	CLK_CON_GAT_GOUT_CAM_SMMU_CAM_ACLK,
	CLK_CON_GAT_GOUT_CAM_SYSREG_CAM_PCLK,
};

/* List of parent clocks for Muxes in CMU_CAM */
PNAME(mout_cam_bus_user_p)	= { "oscclk", "dout_cam_bus" };

static const struct samsung_mux_clock cam_mux_clks[] __initconst = {
	MUX(CLK_MOUT_CAM_BUS_USER, "mout_cam_bus_user", mout_cam_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_CAM_BUS_USER, 4, 1),
};

static const struct samsung_div_clock cam_div_clks[] __initconst = {
	DIV(CLK_DOUT_CAM_BUSP, "dout_cam_busp", "mout_cam_bus_user",
	    CLK_CON_DIV_DIV_CLK_CAM_BUSP, 0, 2),
};

static const struct samsung_gate_clock cam_gate_clks[] __initconst = {
	GATE(CLK_GOUT_CAM_CMU_CAM_PCLK, "gout_cam_cmu_cam_pclk",
	     "dout_cam_busp", CLK_CON_GAT_CLK_BLK_CAM_UID_CAM_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_CAM_3AA_ACLK, "gout_cam_3aa_aclk", "mout_cam_bus_user",
	     CLK_CON_GAT_GOUT_CAM_3AA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_CSIS0_ACLK, "gout_cam_csis0_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_CSIS0_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_CSIS1_ACLK, "gout_cam_csis1_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_CSIS1_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_CSIS2_ACLK, "gout_cam_csis2_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_CSIS2_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_CSIS3_ACLK, "gout_cam_csis3_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_CSIS3_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_DMA_ACLK, "gout_cam_dma_aclk", "mout_cam_bus_user",
	     CLK_CON_GAT_GOUT_CAM_DMA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_PAFSTAT_CORE_ACLK, "gout_cam_pafstat_core_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_PAFSTAT_CORE_ACLK, 21,
	     0, 0),
	GATE(CLK_GOUT_CAM_SMMU_CAM_ACLK, "gout_cam_smmu_cam_aclk",
	     "mout_cam_bus_user", CLK_CON_GAT_GOUT_CAM_SMMU_CAM_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_RDMA_ACLK, "gout_cam_rdma_aclk", "mout_cam_bus_user",
	     CLK_CON_GAT_GOUT_CAM_RDMA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CAM_SYSREG_CAM_PCLK, "gout_cam_sysreg_cam_pclk",
	     "dout_cam_busp", CLK_CON_GAT_GOUT_CAM_SYSREG_CAM_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
};

static const struct samsung_cmu_info cam_cmu_info __initconst = {
	.mux_clks		= cam_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(cam_mux_clks),
	.div_clks		= cam_div_clks,
	.nr_div_clks		= ARRAY_SIZE(cam_div_clks),
	.gate_clks		= cam_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(cam_gate_clks),
	.nr_clk_ids		= CLKS_NR_CAM,
	.clk_regs		= cam_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(cam_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_CMGP ------------------------------------------------------------ */

/* Register Offset definitions for CMU_CMGP (0x11c00000) */
#define CLK_CON_MUX_MUX_CLK_CMGP_ADC		0x1000
#define CLK_CON_MUX_MUX_CLK_CMGP_I2C		0x1004
#define CLK_CON_MUX_MUX_CLK_CMGP_USI00		0x1008
#define CLK_CON_MUX_MUX_CLK_CMGP_USI01		0x100c
#define CLK_CON_MUX_MUX_CLK_CMGP_USI02		0x1010
#define CLK_CON_MUX_MUX_CLK_CMGP_USI03		0x1014
#define CLK_CON_MUX_MUX_CLK_CMGP_USI04		0x1018
#define CLK_CON_DIV_DIV_CLK_CMGP_ADC		0x1800
#define CLK_CON_DIV_DIV_CLK_CMGP_I2C		0x1804
#define CLK_CON_DIV_DIV_CLK_CMGP_USI00		0x1808
#define CLK_CON_DIV_DIV_CLK_CMGP_USI01		0x180c
#define CLK_CON_DIV_DIV_CLK_CMGP_USI02		0x1810
#define CLK_CON_DIV_DIV_CLK_CMGP_USI03		0x1814
#define CLK_CON_DIV_DIV_CLK_CMGP_USI04		0x1818
#define CLK_CON_GAT_CLK_BLK_CMGP_UID_CMGP_PCLK	0x2004
#define CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S0	0x200c
#define CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S1	0x2010
#define CLK_CON_GAT_GOUT_CMGP_GPIO_PCLK		0x2014
#define CLK_CON_GAT_GOUT_CMGP_I2C_00_IPCLK	0x2018
#define CLK_CON_GAT_GOUT_CMGP_I2C_00_PCLK	0x201c
#define CLK_CON_GAT_GOUT_CMGP_I2C_01_IPCLK	0x2020
#define CLK_CON_GAT_GOUT_CMGP_I2C_01_PCLK	0x2024
#define CLK_CON_GAT_GOUT_CMGP_I2C_02_IPCLK	0x2028
#define CLK_CON_GAT_GOUT_CMGP_I2C_02_PCLK	0x202c
#define CLK_CON_GAT_GOUT_CMGP_I2C_03_IPCLK	0x2030
#define CLK_CON_GAT_GOUT_CMGP_I2C_03_PCLK	0x2034
#define CLK_CON_GAT_GOUT_CMGP_I2C_04_IPCLK	0x2038
#define CLK_CON_GAT_GOUT_CMGP_I2C_04_PCLK	0x203c
#define CLK_CON_GAT_GOUT_CMGP_SYSREG_CMGP_PCLK	0x2074
#define CLK_CON_GAT_GOUT_CMGP_USI_00_IPCLK	0x2078
#define CLK_CON_GAT_GOUT_CMGP_USI_00_PCLK	0x207c
#define CLK_CON_GAT_GOUT_CMGP_USI_01_IPCLK	0x2080
#define CLK_CON_GAT_GOUT_CMGP_USI_01_PCLK	0x2084
#define CLK_CON_GAT_GOUT_CMGP_USI_02_IPCLK	0x2088
#define CLK_CON_GAT_GOUT_CMGP_USI_02_PCLK	0x208c
#define CLK_CON_GAT_GOUT_CMGP_USI_03_IPCLK	0x2090
#define CLK_CON_GAT_GOUT_CMGP_USI_03_PCLK	0x2094
#define CLK_CON_GAT_GOUT_CMGP_USI_04_IPCLK	0x2098
#define CLK_CON_GAT_GOUT_CMGP_USI_04_PCLK	0x209c

static const unsigned long cmgp_clk_regs[] __initconst = {
	CLK_CON_MUX_MUX_CLK_CMGP_ADC,
	CLK_CON_MUX_MUX_CLK_CMGP_I2C,
	CLK_CON_MUX_MUX_CLK_CMGP_USI00,
	CLK_CON_MUX_MUX_CLK_CMGP_USI01,
	CLK_CON_MUX_MUX_CLK_CMGP_USI02,
	CLK_CON_MUX_MUX_CLK_CMGP_USI03,
	CLK_CON_MUX_MUX_CLK_CMGP_USI04,
	CLK_CON_DIV_DIV_CLK_CMGP_ADC,
	CLK_CON_DIV_DIV_CLK_CMGP_I2C,
	CLK_CON_DIV_DIV_CLK_CMGP_USI00,
	CLK_CON_DIV_DIV_CLK_CMGP_USI01,
	CLK_CON_DIV_DIV_CLK_CMGP_USI02,
	CLK_CON_DIV_DIV_CLK_CMGP_USI03,
	CLK_CON_DIV_DIV_CLK_CMGP_USI04,
	CLK_CON_GAT_CLK_BLK_CMGP_UID_CMGP_PCLK,
	CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S0,
	CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S1,
	CLK_CON_GAT_GOUT_CMGP_GPIO_PCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_00_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_00_PCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_01_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_01_PCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_02_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_02_PCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_03_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_03_PCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_04_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_I2C_04_PCLK,
	CLK_CON_GAT_GOUT_CMGP_SYSREG_CMGP_PCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_00_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_00_PCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_01_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_01_PCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_02_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_02_PCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_03_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_03_PCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_04_IPCLK,
	CLK_CON_GAT_GOUT_CMGP_USI_04_PCLK,
};

/* List of parent clocks for Muxes in CMU_CMGP */
PNAME(mout_cmgp_adc_p)		= { "oscclk", "dout_cmgp_adc" };
PNAME(mout_cmgp_bus_p)		= { "oscclk", "gout_apm_cmgp_bus" };

static const struct samsung_mux_clock cmgp_mux_clks[] __initconst = {
	MUX(CLK_MOUT_CMGP_ADC, "mout_cmgp_adc", mout_cmgp_adc_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_ADC, 0, 1),
	MUX(CLK_MOUT_CMGP_I2C, "mout_cmgp_i2c", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_I2C, 0, 1),
	MUX(CLK_MOUT_CMGP_USI00, "mout_cmgp_usi00", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_USI00, 0, 1),
	MUX(CLK_MOUT_CMGP_USI01, "mout_cmgp_usi01", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_USI01, 0, 1),
	MUX(CLK_MOUT_CMGP_USI02, "mout_cmgp_usi02", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_USI02, 0, 1),
	MUX(CLK_MOUT_CMGP_USI03, "mout_cmgp_usi03", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_USI03, 0, 1),
	MUX(CLK_MOUT_CMGP_USI04, "mout_cmgp_usi04", mout_cmgp_bus_p,
	    CLK_CON_MUX_MUX_CLK_CMGP_USI04, 0, 1),
};

static const struct samsung_div_clock cmgp_div_clks[] __initconst = {
	DIV(CLK_DOUT_CMGP_ADC, "dout_cmgp_adc", "gout_apm_cmgp_bus",
	    CLK_CON_DIV_DIV_CLK_CMGP_ADC, 0, 4),
	DIV(CLK_DOUT_CMGP_I2C, "dout_cmgp_i2c", "mout_cmgp_i2c",
	    CLK_CON_DIV_DIV_CLK_CMGP_I2C, 0, 4),
	DIV(CLK_DOUT_CMGP_USI00, "dout_cmgp_usi00", "mout_cmgp_usi00",
	    CLK_CON_DIV_DIV_CLK_CMGP_USI00, 0, 4),
	DIV(CLK_DOUT_CMGP_USI01, "dout_cmgp_usi01", "mout_cmgp_usi01",
	    CLK_CON_DIV_DIV_CLK_CMGP_USI01, 0, 4),
	DIV(CLK_DOUT_CMGP_USI02, "dout_cmgp_usi02", "mout_cmgp_usi02",
	    CLK_CON_DIV_DIV_CLK_CMGP_USI02, 0, 4),
	DIV(CLK_DOUT_CMGP_USI03, "dout_cmgp_usi03", "mout_cmgp_usi03",
	    CLK_CON_DIV_DIV_CLK_CMGP_USI03, 0, 4),
	DIV(CLK_DOUT_CMGP_USI04, "dout_cmgp_usi04", "mout_cmgp_usi04",
	    CLK_CON_DIV_DIV_CLK_CMGP_USI04, 0, 4),
};

static const struct samsung_gate_clock cmgp_gate_clks[] __initconst = {
	GATE(CLK_GOUT_CMGP_CMU_CMGP_PCLK, "gout_cmgp_cmu_cmgp_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_CLK_BLK_CMGP_UID_CMGP_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_CMGP_ADC_PCLK_S0, "gout_cmgp_adc_pclk_s0",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S0, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_ADC_PCLK_S1, "gout_cmgp_adc_pclk_s1",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_ADC_PCLK_S1, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_GPIO_PCLK, "gout_cmgp_gpio_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_GPIO_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_CMGP_I2C00_IPCLK, "gout_cmgp_i2c00_ipclk",
	     "dout_cmgp_i2c", CLK_CON_GAT_GOUT_CMGP_I2C_00_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C00_PCLK, "gout_cmgp_i2c00_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_I2C_00_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C01_IPCLK, "gout_cmgp_i2c01_ipclk",
	     "dout_cmgp_i2c", CLK_CON_GAT_GOUT_CMGP_I2C_01_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C01_PCLK, "gout_cmgp_i2c01_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_I2C_01_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C02_IPCLK, "gout_cmgp_i2c02_ipclk",
	     "dout_cmgp_i2c", CLK_CON_GAT_GOUT_CMGP_I2C_02_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C02_PCLK, "gout_cmgp_i2c02_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_I2C_02_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C03_IPCLK, "gout_cmgp_i2c03_ipclk",
	     "dout_cmgp_i2c", CLK_CON_GAT_GOUT_CMGP_I2C_03_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C03_PCLK, "gout_cmgp_i2c03_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_I2C_03_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C04_IPCLK, "gout_cmgp_i2c04_ipclk",
	     "dout_cmgp_i2c", CLK_CON_GAT_GOUT_CMGP_I2C_04_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_I2C04_PCLK, "gout_cmgp_i2c04_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_I2C_04_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_SYSREG_CMGP_PCLK, "gout_cmgp_sysreg_cmgp_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_SYSREG_CMGP_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_CMGP_USI00_IPCLK, "gout_cmgp_usi00_ipclk",
	     "dout_cmgp_usi00", CLK_CON_GAT_GOUT_CMGP_USI_00_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI00_PCLK, "gout_cmgp_usi00_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_USI_00_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI01_IPCLK, "gout_cmgp_usi01_ipclk",
	     "dout_cmgp_usi01", CLK_CON_GAT_GOUT_CMGP_USI_01_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI01_PCLK, "gout_cmgp_usi01_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_USI_01_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI02_IPCLK, "gout_cmgp_usi02_ipclk",
	     "dout_cmgp_usi02", CLK_CON_GAT_GOUT_CMGP_USI_02_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI02_PCLK, "gout_cmgp_usi02_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_USI_02_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI03_IPCLK, "gout_cmgp_usi03_ipclk",
	     "dout_cmgp_usi03", CLK_CON_GAT_GOUT_CMGP_USI_03_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI03_PCLK, "gout_cmgp_usi03_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_USI_03_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI04_IPCLK, "gout_cmgp_usi04_ipclk",
	     "dout_cmgp_usi04", CLK_CON_GAT_GOUT_CMGP_USI_04_IPCLK, 21, 0, 0),
	GATE(CLK_GOUT_CMGP_USI04_PCLK, "gout_cmgp_usi04_pclk",
	     "gout_apm_cmgp_bus", CLK_CON_GAT_GOUT_CMGP_USI_04_PCLK, 21, 0, 0),
};

static const struct samsung_cmu_info cmgp_cmu_info __initconst = {
	.mux_clks		= cmgp_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(cmgp_mux_clks),
	.div_clks		= cmgp_div_clks,
	.nr_div_clks		= ARRAY_SIZE(cmgp_div_clks),
	.gate_clks		= cmgp_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(cmgp_gate_clks),
	.nr_clk_ids		= CLKS_NR_CMGP,
	.clk_regs		= cmgp_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(cmgp_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_CORE ------------------------------------------------------------ */

/* Register Offset definitions for CMU_CORE (0x120f0000) */
#define PLL_CON0_MUX_CLKCMU_CORE_BUS_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_CORE_CCI_USER	0x0120
#define PLL_CON0_MUX_CLKCMU_CORE_G3D_USER	0x0140
#define CLK_CON_MUX_MUX_CLK_CORE_GIC		0x1000
#define CLK_CON_DIV_DIV_CLK_CORE_BUSP		0x1800
#define CLK_CON_GAT_CLK_BLK_CORE_UID_CORE_PCLK	0x2000
#define CLK_CON_GAT_GOUT_CORE_CCI_550_ACLK	0x2044
#define CLK_CON_GAT_GOUT_CORE_GIC400_CLK	0x204c
#define CLK_CON_GAT_GOUT_CORE_PDMA_ACLK		0x2118
#define CLK_CON_GAT_GOUT_CORE_SIREX_ACLK	0x2174
#define CLK_CON_GAT_GOUT_CORE_SIREX_PCLK	0x2178
#define CLK_CON_GAT_GOUT_CORE_SPDMA_ACLK	0x217c
#define CLK_CON_GAT_GOUT_CORE_SYSREG_CORE_PCLK	0x2180
#define CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_ACLK	0x2184
#define CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_CCLK	0x2188
#define CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_GCLK	0x218c
#define CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_PCLK	0x2190
#define CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_ACLK	0x2194
#define CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_PCLK	0x2198
#define CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_ACLK_P_CORE	0x219c
#define CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_CCLK_P_CORE	0x21a0
#define CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK		0x21a4
#define CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK_P_CORE	0x21a8

static const unsigned long core_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_CORE_BUS_USER,
	PLL_CON0_MUX_CLKCMU_CORE_CCI_USER,
	PLL_CON0_MUX_CLKCMU_CORE_G3D_USER,
	CLK_CON_MUX_MUX_CLK_CORE_GIC,
	CLK_CON_DIV_DIV_CLK_CORE_BUSP,
	CLK_CON_GAT_CLK_BLK_CORE_UID_CORE_PCLK,
	CLK_CON_GAT_GOUT_CORE_CCI_550_ACLK,
	CLK_CON_GAT_GOUT_CORE_GIC400_CLK,
	CLK_CON_GAT_GOUT_CORE_PDMA_ACLK,
	CLK_CON_GAT_GOUT_CORE_SIREX_ACLK,
	CLK_CON_GAT_GOUT_CORE_SIREX_PCLK,
	CLK_CON_GAT_GOUT_CORE_SPDMA_ACLK,
	CLK_CON_GAT_GOUT_CORE_SYSREG_CORE_PCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_ACLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_CCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_GCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_PCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_ACLK,
	CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_PCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_ACLK_P_CORE,
	CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_CCLK_P_CORE,
	CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK,
	CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK_P_CORE,
};

/* List of parent clocks for Muxes in CMU_CORE */
PNAME(mout_core_bus_user_p)	= { "oscclk", "dout_core_bus" };
PNAME(mout_core_cci_user_p)	= { "oscclk", "dout_core_cci" };
PNAME(mout_core_g3d_user_p)	= { "oscclk", "dout_core_g3d" };
PNAME(mout_core_gic_p)		= { "dout_core_busp", "oscclk" };

static const struct samsung_mux_clock core_mux_clks[] __initconst = {
	MUX(CLK_MOUT_CORE_BUS_USER, "mout_core_bus_user", mout_core_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_CORE_BUS_USER, 4, 1),
	MUX(CLK_MOUT_CORE_CCI_USER, "mout_core_cci_user", mout_core_cci_user_p,
	    PLL_CON0_MUX_CLKCMU_CORE_CCI_USER, 4, 1),
	MUX(CLK_MOUT_CORE_G3D_USER, "mout_core_g3d_user", mout_core_g3d_user_p,
	    PLL_CON0_MUX_CLKCMU_CORE_G3D_USER, 4, 1),
	MUX(CLK_MOUT_CORE_GIC, "mout_core_gic", mout_core_gic_p,
	    CLK_CON_MUX_MUX_CLK_CORE_GIC, 0, 1),
};

static const struct samsung_div_clock core_div_clks[] __initconst = {
	DIV(CLK_DOUT_CORE_BUSP, "dout_core_busp", "mout_core_bus_user",
	    CLK_CON_DIV_DIV_CLK_CORE_BUSP, 0, 2),
};

static const struct samsung_gate_clock core_gate_clks[] __initconst = {
	GATE(CLK_GOUT_CORE_CMU_CORE_PCLK, "gout_core_cmu_core_pclk",
	     "dout_core_busp", CLK_CON_GAT_CLK_BLK_CORE_UID_CORE_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_CCI_550_ACLK, "gout_core_cci_550_aclk",
	     "mout_core_cci_user", CLK_CON_GAT_GOUT_CORE_CCI_550_ACLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_GIC400_CLK, "gout_core_gic400_clk", "mout_core_gic",
	     CLK_CON_GAT_GOUT_CORE_GIC400_CLK, 21, CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_PDMA_ACLK, "gout_core_pdma_aclk",
	     "mout_core_bus_user", CLK_CON_GAT_GOUT_CORE_PDMA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CORE_SPDMA_ACLK, "gout_core_spdma_aclk",
	     "mout_core_bus_user", CLK_CON_GAT_GOUT_CORE_SPDMA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_CORE_SIREX_ACLK, "gout_core_sirex_aclk",
	     "mout_core_bus_user", CLK_CON_GAT_GOUT_CORE_SIREX_ACLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_SIREX_PCLK, "gout_core_sirex_pclk",
	     "dout_core_busp", CLK_CON_GAT_GOUT_CORE_SIREX_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_SYSREG_CORE_PCLK, "gout_core_sysreg_core_pclk",
	     "dout_core_busp", CLK_CON_GAT_GOUT_CORE_SYSREG_CORE_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_CORE_ACLK, "gout_core_trex_d_core_aclk",
	     "mout_core_bus_user", CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_ACLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_CORE_CCLK, "gout_core_trex_d_core_cclk",
	     "mout_core_cci_user", CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_CCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_CORE_GCLK, "gout_core_trex_d_core_gclk",
	     "mout_core_g3d_user", CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_GCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_CORE_PCLK, "gout_core_trex_d_core_pclk",
	     "dout_core_busp", CLK_CON_GAT_GOUT_CORE_TREX_D_CORE_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_NRT_ACLK, "gout_core_trex_d_nrt_aclk",
	     "mout_core_bus_user", CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_ACLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_D_NRT_PCLK, "gout_core_trex_d_nrt_pclk",
	     "dout_core_busp", CLK_CON_GAT_GOUT_CORE_TREX_D_NRT_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_P_CORE_ACLK_P_CORE,
	     "gout_core_trex_p_core_aclk_p_core", "mout_core_bus_user",
	     CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_ACLK_P_CORE, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_P_CORE_CCLK_P_CORE,
	     "gout_core_trex_p_core_cclk_p_core", "mout_core_cci_user",
	     CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_CCLK_P_CORE, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_P_CORE_PCLK, "gout_core_trex_p_core_pclk",
	     "dout_core_busp", CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK, 21,
	     CLK_IS_CRITICAL, 0),
	GATE(CLK_GOUT_CORE_TREX_P_CORE_PCLK_P_CORE,
	     "gout_core_trex_p_core_pclk_p_core", "dout_core_busp",
	     CLK_CON_GAT_GOUT_CORE_TREX_P_CORE_PCLK_P_CORE, 21,
	     CLK_IS_CRITICAL, 0),
};

static const struct samsung_cmu_info core_cmu_info __initconst = {
	.mux_clks		= core_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(core_mux_clks),
	.div_clks		= core_div_clks,
	.nr_div_clks		= ARRAY_SIZE(core_div_clks),
	.gate_clks		= core_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(core_gate_clks),
	.nr_clk_ids		= CLKS_NR_CORE,
	.clk_regs		= core_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(core_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_DISPAUD --------------------------------------------------------- */

/* Register Offset definitions for CMU_DISPAUD (0x14980000) */
#define PLL_LOCKTIME_PLL_AUD			0x0000
#define PLL_CON0_MUX_CLKCMU_DISPAUD_AUD_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_DISPAUD_CPU_USER	0x0120
#define PLL_CON0_MUX_CLKCMU_DISPAUD_DISP_USER	0x0140
#define PLL_CON0_PLL_AUD			0x0160
#define CLK_CON_MUX_MUX_CLK_AUD_BUS		0x1000
#define CLK_CON_MUX_MUX_CLK_AUD_CPU		0x1004
#define CLK_CON_MUX_MUX_CLK_AUD_CPU_HCH		0x1008
#define CLK_CON_MUX_MUX_CLK_AUD_FM		0x100c
#define CLK_CON_MUX_MUX_CLK_AUD_UAIF0		0x1010
#define CLK_CON_MUX_MUX_CLK_AUD_UAIF1		0x1014
#define CLK_CON_MUX_MUX_CLK_AUD_UAIF2		0x1018
#define CLK_CON_DIV_DIV_CLK_AUD_AUDIF		0x1800
#define CLK_CON_DIV_DIV_CLK_AUD_BUS		0x1808
#define CLK_CON_DIV_DIV_CLK_AUD_CPU		0x180c
#define CLK_CON_DIV_DIV_CLK_AUD_CPU_ACLK	0x1810
#define CLK_CON_DIV_DIV_CLK_AUD_CPU_PCLKDBG	0x1814
#define CLK_CON_DIV_DIV_CLK_AUD_DSIF		0x1818
#define CLK_CON_DIV_DIV_CLK_AUD_FM		0x181c
#define CLK_CON_DIV_DIV_CLK_AUD_FM_SPDY		0x1820
#define CLK_CON_DIV_DIV_CLK_AUD_UAIF0		0x1824
#define CLK_CON_DIV_DIV_CLK_AUD_UAIF1		0x1828
#define CLK_CON_DIV_DIV_CLK_AUD_UAIF2		0x182c
#define CLK_CON_DIV_DIV_CLK_DISPAUD_BUSP	0x1830
#define CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF0	0x2000
#define CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF1	0x2004
#define CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF2	0x2008
#define CLK_CON_GAT_CLK_BLK_DISPAUD_CMU_PCLK	0x200c
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_ACLK	0x2020
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_DSIF	0x2024
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_SPDY	0x2028
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_ASB	0x202c
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_CA7	0x2030
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_DBG	0x2034
#define CLK_CON_GAT_GOUT_DISPAUD_ABOX_OSC_SPDY	0x2038
#define CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DECON	0x2060
#define CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DMA	0x2064
#define CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DPP	0x2068
#define CLK_CON_GAT_GOUT_DISPAUD_GPIO_PCLK	0x206c
#define CLK_CON_GAT_GOUT_DISPAUD_SMMU_ABOX_CLK	0x20b0
#define CLK_CON_GAT_GOUT_DISPAUD_SMMU_DPU_CLK	0x20b4
#define CLK_CON_GAT_GOUT_DISPAUD_SYSREG_PCLK	0x20b8
#define CLK_CON_GAT_GOUT_DISPAUD_WDT_AUD_PCLK	0x20bc

static const unsigned long dispaud_clk_regs[] __initconst = {
	PLL_LOCKTIME_PLL_AUD,
	PLL_CON0_MUX_CLKCMU_DISPAUD_AUD_USER,
	PLL_CON0_MUX_CLKCMU_DISPAUD_CPU_USER,
	PLL_CON0_MUX_CLKCMU_DISPAUD_DISP_USER,
	PLL_CON0_PLL_AUD,
	CLK_CON_MUX_MUX_CLK_AUD_BUS,
	CLK_CON_MUX_MUX_CLK_AUD_CPU,
	CLK_CON_MUX_MUX_CLK_AUD_CPU_HCH,
	CLK_CON_MUX_MUX_CLK_AUD_FM,
	CLK_CON_MUX_MUX_CLK_AUD_UAIF0,
	CLK_CON_MUX_MUX_CLK_AUD_UAIF1,
	CLK_CON_MUX_MUX_CLK_AUD_UAIF2,
	CLK_CON_DIV_DIV_CLK_AUD_AUDIF,
	CLK_CON_DIV_DIV_CLK_AUD_BUS,
	CLK_CON_DIV_DIV_CLK_AUD_CPU,
	CLK_CON_DIV_DIV_CLK_AUD_CPU_ACLK,
	CLK_CON_DIV_DIV_CLK_AUD_CPU_PCLKDBG,
	CLK_CON_DIV_DIV_CLK_AUD_DSIF,
	CLK_CON_DIV_DIV_CLK_AUD_FM,
	CLK_CON_DIV_DIV_CLK_AUD_FM_SPDY,
	CLK_CON_DIV_DIV_CLK_AUD_UAIF0,
	CLK_CON_DIV_DIV_CLK_AUD_UAIF1,
	CLK_CON_DIV_DIV_CLK_AUD_UAIF2,
	CLK_CON_DIV_DIV_CLK_DISPAUD_BUSP,
	CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF0,
	CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF1,
	CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF2,
	CLK_CON_GAT_CLK_BLK_DISPAUD_CMU_PCLK,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_ACLK,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_DSIF,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_SPDY,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_ASB,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_CA7,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_DBG,
	CLK_CON_GAT_GOUT_DISPAUD_ABOX_OSC_SPDY,
	CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DECON,
	CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DMA,
	CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DPP,
	CLK_CON_GAT_GOUT_DISPAUD_GPIO_PCLK,
	CLK_CON_GAT_GOUT_DISPAUD_SMMU_ABOX_CLK,
	CLK_CON_GAT_GOUT_DISPAUD_SMMU_DPU_CLK,
	CLK_CON_GAT_GOUT_DISPAUD_SYSREG_PCLK,
	CLK_CON_GAT_GOUT_DISPAUD_WDT_AUD_PCLK,
};

static const struct samsung_pll_clock dispaud_pll_clks[] __initconst = {
	PLL(pll_1061x, CLK_FOUT_AUD_PLL, "fout_aud_pll", "oscclk",
	    PLL_LOCKTIME_PLL_AUD, PLL_CON0_PLL_AUD, NULL),
};

/* List of parent clocks for Muxes in CMU_DISPAUD */
PNAME(mout_aud_pll_p)		= { "oscclk", "fout_aud_pll" };
PNAME(mout_dispaud_aud_user_p)	= { "oscclk", "dout_dispaud_aud" };
PNAME(mout_dispaud_cpu_user_p)	= { "oscclk", "dout_dispaud_cpu" };
PNAME(mout_dispaud_disp_user_p)	= { "oscclk", "dout_dispaud_disp" };
PNAME(mout_aud_bus_p)		= { "dout_aud_bus", "mout_dispaud_aud_user" };
PNAME(mout_aud_cpu_p)		= { "dout_aud_cpu", "mout_dispaud_cpu_user" };
PNAME(mout_aud_cpu_hch_p)	= { "mout_aud_cpu", "oscclk" };
PNAME(mout_aud_fm_p)		= { "oscclk", "dout_aud_fm_spdy" };
PNAME(mout_aud_uaif0_p)		= { "dout_aud_uaif0", "oscclk" };
PNAME(mout_aud_uaif1_p)		= { "dout_aud_uaif1", "oscclk" };
PNAME(mout_aud_uaif2_p)		= { "dout_aud_uaif2", "oscclk" };

static const struct samsung_mux_clock dispaud_mux_clks[] __initconst = {
	MUX_F(CLK_MOUT_AUD_PLL, "mout_aud_pll", mout_aud_pll_p,
	      PLL_CON0_PLL_AUD, 4, 1, CLK_SET_RATE_PARENT, 0),
	MUX(CLK_MOUT_DISPAUD_AUD_USER, "mout_dispaud_aud_user",
	    mout_dispaud_aud_user_p, PLL_CON0_MUX_CLKCMU_DISPAUD_AUD_USER,
	    4, 1),
	MUX(CLK_MOUT_DISPAUD_CPU_USER, "mout_dispaud_cpu_user",
	    mout_dispaud_cpu_user_p, PLL_CON0_MUX_CLKCMU_DISPAUD_CPU_USER,
	    4, 1),
	MUX(CLK_MOUT_DISPAUD_DISP_USER, "mout_dispaud_disp_user",
	    mout_dispaud_disp_user_p, PLL_CON0_MUX_CLKCMU_DISPAUD_DISP_USER,
	    4, 1),
	MUX(CLK_MOUT_AUD_BUS, "mout_aud_bus", mout_aud_bus_p,
	    CLK_CON_MUX_MUX_CLK_AUD_BUS, 0, 1),
	MUX(CLK_MOUT_AUD_CPU, "mout_aud_cpu", mout_aud_cpu_p,
	    CLK_CON_MUX_MUX_CLK_AUD_CPU, 0, 1),
	MUX(CLK_MOUT_AUD_CPU_HCH, "mout_aud_cpu_hch", mout_aud_cpu_hch_p,
	    CLK_CON_MUX_MUX_CLK_AUD_CPU_HCH, 0, 1),
	MUX(CLK_MOUT_AUD_FM, "mout_aud_fm", mout_aud_fm_p,
	    CLK_CON_MUX_MUX_CLK_AUD_FM, 0, 1),
	MUX(CLK_MOUT_AUD_UAIF0, "mout_aud_uaif0", mout_aud_uaif0_p,
	    CLK_CON_MUX_MUX_CLK_AUD_UAIF0, 0, 1),
	MUX(CLK_MOUT_AUD_UAIF1, "mout_aud_uaif1", mout_aud_uaif1_p,
	    CLK_CON_MUX_MUX_CLK_AUD_UAIF1, 0, 1),
	MUX(CLK_MOUT_AUD_UAIF2, "mout_aud_uaif2", mout_aud_uaif2_p,
	    CLK_CON_MUX_MUX_CLK_AUD_UAIF2, 0, 1),
};

static const struct samsung_div_clock dispaud_div_clks[] __initconst = {
	DIV_F(CLK_DOUT_AUD_AUDIF, "dout_aud_audif", "mout_aud_pll",
	      CLK_CON_DIV_DIV_CLK_AUD_AUDIF, 0, 9, 0,
	      CLK_DIVIDER_ROUND_CLOSEST),
	DIV(CLK_DOUT_AUD_BUS, "dout_aud_bus", "mout_aud_pll",
	    CLK_CON_DIV_DIV_CLK_AUD_BUS, 0, 3),
	DIV(CLK_DOUT_AUD_CPU, "dout_aud_cpu", "mout_aud_pll",
	    CLK_CON_DIV_DIV_CLK_AUD_CPU, 0, 4),
	DIV(CLK_DOUT_AUD_CPU_ACLK, "dout_aud_cpu_aclk", "mout_aud_cpu_hch",
	    CLK_CON_DIV_DIV_CLK_AUD_CPU_ACLK, 0, 3),
	DIV(CLK_DOUT_AUD_CPU_PCLKDBG, "dout_aud_cpu_pclkdbg",
	    "mout_aud_cpu_hch", CLK_CON_DIV_DIV_CLK_AUD_CPU_PCLKDBG, 0, 3),
	DIV_F(CLK_DOUT_AUD_DSIF, "dout_aud_dsif", "dout_aud_audif",
	      CLK_CON_DIV_DIV_CLK_AUD_DSIF, 0, 9, 0,
	      CLK_DIVIDER_ROUND_CLOSEST),
	DIV(CLK_DOUT_AUD_FM_SPDY, "dout_aud_fm_spdy", "oscclk",
	    CLK_CON_DIV_DIV_CLK_AUD_FM_SPDY, 0, 1),
	DIV(CLK_DOUT_AUD_FM, "dout_aud_fm", "mout_aud_fm",
	    CLK_CON_DIV_DIV_CLK_AUD_FM, 0, 10),
	DIV_F(CLK_DOUT_AUD_UAIF0, "dout_aud_uaif0", "dout_aud_audif",
	      CLK_CON_DIV_DIV_CLK_AUD_UAIF0, 0, 9, 0,
	      CLK_DIVIDER_ROUND_CLOSEST),
	DIV_F(CLK_DOUT_AUD_UAIF1, "dout_aud_uaif1", "dout_aud_audif",
	      CLK_CON_DIV_DIV_CLK_AUD_UAIF1, 0, 9, 0,
	      CLK_DIVIDER_ROUND_CLOSEST),
	DIV_F(CLK_DOUT_AUD_UAIF2, "dout_aud_uaif2", "dout_aud_audif",
	      CLK_CON_DIV_DIV_CLK_AUD_UAIF2, 0, 9, 0,
	      CLK_DIVIDER_ROUND_CLOSEST),
	DIV(CLK_DOUT_DISPAUD_BUSP, "dout_dispaud_busp",
	    "mout_dispaud_disp_user", CLK_CON_DIV_DIV_CLK_DISPAUD_BUSP, 0, 3),
};

static const struct samsung_gate_clock dispaud_gate_clks[] __initconst = {
	GATE(CLK_GOUT_DISPAUD_CMU_DISPAUD_PCLK,
	     "gout_dispaud_cmu_dispaud_pclk", "dout_dispaud_busp",
	     CLK_CON_GAT_CLK_BLK_DISPAUD_CMU_PCLK, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_ABOX_BCLK_UAIF0, "gout_abox_bclk_uaif0",
	     "mout_aud_uaif0", CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF0,
	     21, 0, 0),
	GATE(CLK_GOUT_ABOX_BCLK_UAIF1, "gout_abox_bclk_uaif1",
	     "mout_aud_uaif1", CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF1,
	     21, 0, 0),
	GATE(CLK_GOUT_ABOX_BCLK_UAIF2, "gout_abox_bclk_uaif2",
	     "mout_aud_uaif2", CLK_CON_GAT_CLK_BLK_DISPAUD_BCLK_UAIF2,
	     21, 0, 0),
	GATE(CLK_GOUT_ABOX_ACLK, "gout_abox_aclk", "mout_aud_bus",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_ACLK, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_ABOX_BCLK_DSIF, "gout_abox_bclk_dsif", "dout_aud_dsif",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_DSIF, 21, 0, 0),
	GATE(CLK_GOUT_ABOX_BCLK_SPDY, "gout_abox_bclk_spdy", "dout_aud_fm",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_BCLK_SPDY, 21, 0, 0),
	GATE(CLK_GOUT_ABOX_CCLK_ASB, "gout_abox_cclk_asb", "dout_aud_cpu_aclk",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_ASB, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_ABOX_CCLK_CA7, "gout_abox_cclk_ca7", "mout_aud_cpu_hch",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_CA7, 21, 0, 0),
	GATE(CLK_GOUT_ABOX_CCLK_DBG, "gout_abox_cclk_dbg",
	     "dout_aud_cpu_pclkdbg", CLK_CON_GAT_GOUT_DISPAUD_ABOX_CCLK_DBG,
	     21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_ABOX_OSC_SPDY, "gout_abox_osc_spdy", "mout_aud_fm",
	     CLK_CON_GAT_GOUT_DISPAUD_ABOX_OSC_SPDY, 21, 0, 0),
	GATE(CLK_GOUT_DPU_ACLK_DECON, "gout_dpu_aclk_decon",
	     "mout_dispaud_disp_user", CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DECON,
	     21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DPU_ACLK_DMA, "gout_dpu_aclk_dma",
	     "mout_dispaud_disp_user", CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DMA,
	     21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DPU_ACLK_DPP, "gout_dpu_aclk_dpp",
	     "mout_dispaud_disp_user", CLK_CON_GAT_GOUT_DISPAUD_DPU_ACLK_DPP,
	     21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DISPAUD_GPIO_PCLK, "gout_dispaud_gpio_pclk",
	     "mout_aud_bus", CLK_CON_GAT_GOUT_DISPAUD_GPIO_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DISPAUD_SMMU_ABOX_CLK, "gout_dispaud_smmu_abox_clk",
	     "mout_aud_bus", CLK_CON_GAT_GOUT_DISPAUD_SMMU_ABOX_CLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DISPAUD_SMMU_DPU_CLK, "gout_dispaud_smmu_dpu_clk",
	     "mout_dispaud_disp_user", CLK_CON_GAT_GOUT_DISPAUD_SMMU_DPU_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_DISPAUD_SYSREG_PCLK, "gout_dispaud_sysreg_pclk",
	     "dout_dispaud_busp", CLK_CON_GAT_GOUT_DISPAUD_SYSREG_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_DISPAUD_WDT_AUD_PCLK, "gout_dispaud_wdt_aud_pclk",
	     "mout_aud_bus", CLK_CON_GAT_GOUT_DISPAUD_WDT_AUD_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
};

static const struct samsung_cmu_info dispaud_cmu_info __initconst = {
	.pll_clks		= dispaud_pll_clks,
	.nr_pll_clks		= ARRAY_SIZE(dispaud_pll_clks),
	.mux_clks		= dispaud_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(dispaud_mux_clks),
	.div_clks		= dispaud_div_clks,
	.nr_div_clks		= ARRAY_SIZE(dispaud_div_clks),
	.gate_clks		= dispaud_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(dispaud_gate_clks),
	.nr_clk_ids		= CLKS_NR_DISPAUD,
	.clk_regs		= dispaud_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(dispaud_clk_regs),
	.clk_name		= "disp",
};

/* ---- CMU_FSYS ------------------------------------------------------------ */

/* Register Offset definitions for CMU_FSYS (0x13400000) */
#define PLL_CON0_MUX_CLKCMU_FSYS_BUS_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_FSYS_MMC_CARD_USER	0x0120
#define PLL_CON0_MUX_CLKCMU_FSYS_MMC_EMBD_USER	0x0140
#define PLL_CON0_MUX_CLKCMU_FSYS_UFS_EMBD_USER	0x0160
#define CLK_CON_GAT_CLK_BLK_FSYS_CMU_FSYS_PCLK	0x2000
#define CLK_CON_GAT_GOUT_FSYS_GPIO_PCLK		0x2014
#define CLK_CON_GAT_GOUT_FSYS_MMC_CARD_ACLK	0x2020
#define CLK_CON_GAT_GOUT_FSYS_MMC_CARD_SDCLKIN	0x2024
#define CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_ACLK	0x2028
#define CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_SDCLKIN	0x202c
#define CLK_CON_GAT_GOUT_FSYS_RTIC_ACLK		0x2040
#define CLK_CON_GAT_GOUT_FSYS_RTIC_PCLK		0x2044
#define CLK_CON_GAT_GOUT_FSYS_SSS_ACLK		0x2048
#define CLK_CON_GAT_GOUT_FSYS_SSS_PCLK		0x204c
#define CLK_CON_GAT_GOUT_FSYS_SYSREG_PCLK	0x2050
#define CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_ACLK	0x2054
#define CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_UNIPRO	0x2058
#define CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_FMP_CLK	0x205c

static const unsigned long fsys_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_FSYS_BUS_USER,
	PLL_CON0_MUX_CLKCMU_FSYS_MMC_CARD_USER,
	PLL_CON0_MUX_CLKCMU_FSYS_MMC_EMBD_USER,
	PLL_CON0_MUX_CLKCMU_FSYS_UFS_EMBD_USER,
	CLK_CON_GAT_CLK_BLK_FSYS_CMU_FSYS_PCLK,
	CLK_CON_GAT_GOUT_FSYS_GPIO_PCLK,
	CLK_CON_GAT_GOUT_FSYS_MMC_CARD_ACLK,
	CLK_CON_GAT_GOUT_FSYS_MMC_CARD_SDCLKIN,
	CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_ACLK,
	CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_SDCLKIN,
	CLK_CON_GAT_GOUT_FSYS_SYSREG_PCLK,
	CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_ACLK,
	CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_UNIPRO,
};

/* List of parent clocks for Muxes in CMU_FSYS */
PNAME(mout_fsys_bus_user_p)		= { "oscclk", "dout_fsys_bus" };
PNAME(mout_fsys_mmc_card_user_p)	= { "oscclk", "dout_fsys_mmc_card" };
PNAME(mout_fsys_mmc_embd_user_p)	= { "oscclk", "dout_fsys_mmc_embd" };
PNAME(mout_fsys_ufs_embd_user_p)	= { "oscclk", "dout_fsys_ufs_embd" };

static const struct samsung_mux_clock fsys_mux_clks[] __initconst = {
	MUX(CLK_MOUT_FSYS_BUS_USER, "mout_fsys_bus_user", mout_fsys_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_FSYS_BUS_USER, 4, 1),
	MUX_F(CLK_MOUT_FSYS_MMC_CARD_USER, "mout_fsys_mmc_card_user",
	      mout_fsys_mmc_card_user_p,
	      PLL_CON0_MUX_CLKCMU_FSYS_MMC_CARD_USER, 4, 1,
	      CLK_SET_RATE_PARENT, 0),
	MUX_F(CLK_MOUT_FSYS_MMC_EMBD_USER, "mout_fsys_mmc_embd_user",
	      mout_fsys_mmc_embd_user_p,
	      PLL_CON0_MUX_CLKCMU_FSYS_MMC_EMBD_USER, 4, 1,
	      CLK_SET_RATE_PARENT, 0),
	MUX(CLK_MOUT_FSYS_UFS_EMBD_USER, "mout_fsys_ufs_embd_user",
	    mout_fsys_ufs_embd_user_p,
	    PLL_CON0_MUX_CLKCMU_FSYS_UFS_EMBD_USER, 4, 1),
};

static const struct samsung_gate_clock fsys_gate_clks[] __initconst = {
	GATE(CLK_GOUT_FSYS_CMU_FSYS_PCLK, "gout_fsys_cmu_fsys_pclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_CLK_BLK_FSYS_CMU_FSYS_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_FSYS_GPIO_PCLK, "gout_fsys_gpio_pclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_GOUT_FSYS_GPIO_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_FSYS_MMC_CARD_ACLK, "gout_fsys_mmc_card_aclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_GOUT_FSYS_MMC_CARD_ACLK,
	     21, 0, 0),
	GATE(CLK_GOUT_FSYS_MMC_CARD_SDCLKIN, "gout_fsys_mmc_card_sdclkin",
	     "mout_fsys_mmc_card_user", CLK_CON_GAT_GOUT_FSYS_MMC_CARD_SDCLKIN,
	     21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_FSYS_MMC_EMBD_ACLK, "gout_fsys_mmc_embd_aclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_ACLK,
	     21, 0, 0),
	GATE(CLK_GOUT_FSYS_MMC_EMBD_SDCLKIN, "gout_fsys_mmc_embd_sdclkin",
	     "mout_fsys_mmc_embd_user", CLK_CON_GAT_GOUT_FSYS_MMC_EMBD_SDCLKIN,
	     21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_FSYS_SYSREG_PCLK, "gout_fsys_sysreg_pclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_GOUT_FSYS_SYSREG_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_FSYS_UFS_EMBD_ACLK, "gout_fsys_ufs_embd_aclk",
	     "mout_fsys_bus_user", CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_ACLK,
	     21, 0, 0),
	GATE(CLK_GOUT_FSYS_UFS_EMBD_UNIPRO_CLK,
	     "gout_fsys_ufs_embd_unipro_clk", "mout_fsys_ufs_embd_user",
	     CLK_CON_GAT_GOUT_FSYS_UFS_EMBD_UNIPRO, 21, 0, 0),
};

static const struct samsung_cmu_info fsys_cmu_info __initconst = {
	.mux_clks		= fsys_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(fsys_mux_clks),
	.gate_clks		= fsys_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(fsys_gate_clks),
	.nr_clk_ids		= CLKS_NR_FSYS,
	.clk_regs		= fsys_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(fsys_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_G2D ------------------------------------------------------------- */

/* Register Offset definitions for CMU_G2D (0x12e00000) */
#define PLL_CON0_MUX_CLKCMU_G2D_G2D_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_G2D_MSCL_USER	0x0120
#define CLK_CON_DIV_DIV_CLK_G2D_BUSP		0x1800
#define CLK_CON_GAT_CLK_BLK_G2D_CMU_G2D_PCLK	0x2000
#define CLK_CON_GAT_GOUT_G2D_G2D_ACLK		0x2028
#define CLK_CON_GAT_GOUT_G2D_JPEG_FIMP_CLK	0x202c
#define CLK_CON_GAT_GOUT_G2D_MSCL_ACLK		0x2038
#define CLK_CON_GAT_GOUT_G2D_SYSMMU_CLK		0x2054
#define CLK_CON_GAT_GOUT_G2D_SYSREG_PCLK	0x2058

static const unsigned long g2d_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_G2D_G2D_USER,
	PLL_CON0_MUX_CLKCMU_G2D_MSCL_USER,
	CLK_CON_DIV_DIV_CLK_G2D_BUSP,
	CLK_CON_GAT_CLK_BLK_G2D_CMU_G2D_PCLK,
	CLK_CON_GAT_GOUT_G2D_G2D_ACLK,
	CLK_CON_GAT_GOUT_G2D_JPEG_FIMP_CLK,
	CLK_CON_GAT_GOUT_G2D_MSCL_ACLK,
	CLK_CON_GAT_GOUT_G2D_SYSMMU_CLK,
	CLK_CON_GAT_GOUT_G2D_SYSREG_PCLK,
};

/* List of parent clocks for Muxes in CMU_G2D */
PNAME(mout_g2d_g2d_user_p)	= { "oscclk", "dout_g2d_g2d" };
PNAME(mout_g2d_mscl_user_p)	= { "oscclk", "dout_g2d_mscl" };

static const struct samsung_mux_clock g2d_mux_clks[] __initconst = {
	MUX(CLK_MOUT_G2D_G2D_USER, "mout_g2d_g2d_user", mout_g2d_g2d_user_p,
	    PLL_CON0_MUX_CLKCMU_G2D_G2D_USER, 4, 1),
	MUX(CLK_MOUT_G2D_MSCL_USER, "mout_g2d_mscl_user", mout_g2d_mscl_user_p,
	    PLL_CON0_MUX_CLKCMU_G2D_MSCL_USER, 4, 1),
};

static const struct samsung_div_clock g2d_div_clks[] __initconst = {
	DIV(CLK_DOUT_G2D_BUSP, "dout_g2d_busp", "mout_g2d_mscl_user",
	    CLK_CON_DIV_DIV_CLK_G2D_BUSP, 0, 3),
};

static const struct samsung_gate_clock g2d_gate_clks[] __initconst = {
	GATE(CLK_GOUT_G2D_CMU_G2D_PCLK, "gout_g2d_cmu_g2d_pclk",
	     "dout_g2d_busp", CLK_CON_GAT_CLK_BLK_G2D_CMU_G2D_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_G2D_G2D_ACLK, "gout_g2d_g2d_aclk", "mout_g2d_g2d_user",
	     CLK_CON_GAT_GOUT_G2D_G2D_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_G2D_JPEG_FIMP_CLK, "gout_g2d_jpeg_fimp_clk",
	     "mout_g2d_mscl_user", CLK_CON_GAT_GOUT_G2D_JPEG_FIMP_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_G2D_MSCL_ACLK, "gout_g2d_mscl_aclk",
	     "mout_g2d_mscl_user", CLK_CON_GAT_GOUT_G2D_MSCL_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_G2D_SYSMMU_CLK, "gout_g2d_sysmmu_clk",
	     "mout_g2d_g2d_user", CLK_CON_GAT_GOUT_G2D_SYSMMU_CLK, 21, 0, 0),
	GATE(CLK_GOUT_G2D_SYSREG_PCLK, "gout_g2d_sysreg_pclk", "dout_g2d_busp",
	     CLK_CON_GAT_GOUT_G2D_SYSREG_PCLK, 21, CLK_IGNORE_UNUSED, 0),
};

static const struct samsung_cmu_info g2d_cmu_info __initconst = {
	.mux_clks		= g2d_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(g2d_mux_clks),
	.div_clks		= g2d_div_clks,
	.nr_div_clks		= ARRAY_SIZE(g2d_div_clks),
	.gate_clks		= g2d_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(g2d_gate_clks),
	.nr_clk_ids		= CLKS_NR_G2D,
	.clk_regs		= g2d_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(g2d_clk_regs),
	.clk_name		= "g2d",
};

/* ---- CMU_G3D ------------------------------------------------------------- */

/* Register Offset definitions for CMU_G3D (0x11430000) */
#define PLL_LOCKTIME_PLL_G3D			0x0000
#define PLL_CON0_MUX_CLKCMU_G3D_SWITCH_USER	0x0100
#define PLL_CON0_PLL_G3D			0x0120
#define CLK_CON_MUX_MUX_CLK_G3D_BUSD		0x1004
#define CLK_CON_DIV_DIV_CLK_G3D_BUSP		0x1804
#define CLK_CON_GAT_CLK_BLK_G3D_CMU_G3D_PCLK	0x2000
#define CLK_CON_GAT_CLK_BLK_G3D_G3D_CLK		0x2004
#define CLK_CON_GAT_GOUT_G3D_SYSREG_PCLK	0x2040

static const unsigned long g3d_clk_regs[] __initconst = {
	PLL_LOCKTIME_PLL_G3D,
	PLL_CON0_MUX_CLKCMU_G3D_SWITCH_USER,
	PLL_CON0_PLL_G3D,
	CLK_CON_MUX_MUX_CLK_G3D_BUSD,
	CLK_CON_DIV_DIV_CLK_G3D_BUSP,
	CLK_CON_GAT_CLK_BLK_G3D_CMU_G3D_PCLK,
	CLK_CON_GAT_CLK_BLK_G3D_G3D_CLK,
	CLK_CON_GAT_GOUT_G3D_SYSREG_PCLK,
};

static const struct samsung_pll_clock g3d_pll_clks[] __initconst = {
	PLL(pll_1052x, CLK_FOUT_G3D_PLL, "fout_g3d_pll", "oscclk",
	    PLL_LOCKTIME_PLL_G3D, PLL_CON0_PLL_G3D, NULL),
};

/* List of parent clocks for Muxes in CMU_G3D */
PNAME(mout_g3d_pll_p)		= { "oscclk", "fout_g3d_pll" };
PNAME(mout_g3d_switch_user_p)	= { "oscclk", "dout_g3d_switch" };
PNAME(mout_g3d_busd_p)		= { "mout_g3d_pll", "mout_g3d_switch_user" };

static const struct samsung_mux_clock g3d_mux_clks[] __initconst = {
	MUX_F(CLK_MOUT_G3D_PLL, "mout_g3d_pll", mout_g3d_pll_p,
	      PLL_CON0_PLL_G3D, 4, 1, CLK_SET_RATE_PARENT, 0),
	MUX(CLK_MOUT_G3D_SWITCH_USER, "mout_g3d_switch_user",
	    mout_g3d_switch_user_p, PLL_CON0_MUX_CLKCMU_G3D_SWITCH_USER, 4, 1),
	MUX(CLK_MOUT_G3D_BUSD, "mout_g3d_busd", mout_g3d_busd_p,
	    CLK_CON_MUX_MUX_CLK_G3D_BUSD, 0, 1),
};

static const struct samsung_div_clock g3d_div_clks[] __initconst = {
	DIV(CLK_DOUT_G3D_BUSP, "dout_g3d_busp", "mout_g3d_busd",
	    CLK_CON_DIV_DIV_CLK_G3D_BUSP, 0, 3),
};

static const struct samsung_gate_clock g3d_gate_clks[] __initconst = {
	GATE(CLK_GOUT_G3D_CMU_G3D_PCLK, "gout_g3d_cmu_g3d_pclk",
	     "dout_g3d_busp", CLK_CON_GAT_CLK_BLK_G3D_CMU_G3D_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_G3D_CLK, "gout_g3d_clk", "mout_g3d_busd",
	     CLK_CON_GAT_CLK_BLK_G3D_G3D_CLK, 21, 0, 0),
	GATE(CLK_GOUT_G3D_SYSREG_PCLK, "gout_g3d_sysreg_pclk", "dout_g3d_busp",
	     CLK_CON_GAT_GOUT_G3D_SYSREG_PCLK, 21, CLK_IGNORE_UNUSED, 0),
};

static const struct samsung_cmu_info g3d_cmu_info __initconst = {
	.pll_clks		= g3d_pll_clks,
	.nr_pll_clks		= ARRAY_SIZE(g3d_pll_clks),
	.mux_clks		= g3d_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(g3d_mux_clks),
	.div_clks		= g3d_div_clks,
	.nr_div_clks		= ARRAY_SIZE(g3d_div_clks),
	.gate_clks		= g3d_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(g3d_gate_clks),
	.nr_clk_ids		= CLKS_NR_G3D,
	.clk_regs		= g3d_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(g3d_clk_regs),
	.clk_name		= "switch",
};

/* ---- CMU_ISP ------------------------------------------------------------- */

/* Register Offset definitions for CMU_ISP (0x14700000) */
#define PLL_CON0_MUX_CLKCMU_ISP_BUS_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_ISP_GDC_USER	0x0120
#define PLL_CON0_MUX_CLKCMU_ISP_VRA_USER	0x0140
#define CLK_CON_DIV_DIV_CLK_ISP_BUSP		0x1800
#define CLK_CON_GAT_CLK_BLK_ISP_CMU_ISP_PCLK	0x2000
#define CLK_CON_GAT_GOUT_ISP_GDC_ACLK		0x2024
#define CLK_CON_GAT_GOUT_ISP_ISP_ACLK		0x2028
#define CLK_CON_GAT_GOUT_ISP_MCSC_ACLK		0x202c
#define CLK_CON_GAT_GOUT_ISP_SMMU_ISP0_CLK	0x2038
#define CLK_CON_GAT_GOUT_ISP_SMMU_ISP1_CLK	0x203c
#define CLK_CON_GAT_GOUT_ISP_VRA_ACLK		0x2040
#define CLK_CON_GAT_GOUT_ISP_SYSREG_PCLK	0x2084

static const unsigned long isp_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_ISP_BUS_USER,
	PLL_CON0_MUX_CLKCMU_ISP_GDC_USER,
	PLL_CON0_MUX_CLKCMU_ISP_VRA_USER,
	CLK_CON_DIV_DIV_CLK_ISP_BUSP,
	CLK_CON_GAT_CLK_BLK_ISP_CMU_ISP_PCLK,
	CLK_CON_GAT_GOUT_ISP_GDC_ACLK,
	CLK_CON_GAT_GOUT_ISP_ISP_ACLK,
	CLK_CON_GAT_GOUT_ISP_MCSC_ACLK,
	CLK_CON_GAT_GOUT_ISP_SMMU_ISP0_CLK,
	CLK_CON_GAT_GOUT_ISP_SMMU_ISP1_CLK,
	CLK_CON_GAT_GOUT_ISP_VRA_ACLK,
	CLK_CON_GAT_GOUT_ISP_SYSREG_PCLK,
};

/* List of parent clocks for Muxes in CMU_ISP */
PNAME(mout_isp_bus_user_p)	= { "oscclk", "dout_isp_bus" };
PNAME(mout_isp_gdc_user_p)	= { "oscclk", "dout_isp_gdc" };
PNAME(mout_isp_vra_user_p)	= { "oscclk", "dout_isp_vra" };

static const struct samsung_mux_clock isp_mux_clks[] __initconst = {
	MUX(CLK_MOUT_ISP_BUS_USER, "mout_isp_bus_user", mout_isp_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_ISP_BUS_USER, 4, 1),
	MUX(CLK_MOUT_ISP_GDC_USER, "mout_isp_gdc_user", mout_isp_gdc_user_p,
	    PLL_CON0_MUX_CLKCMU_ISP_GDC_USER, 4, 1),
	MUX(CLK_MOUT_ISP_VRA_USER, "mout_isp_vra_user", mout_isp_vra_user_p,
	    PLL_CON0_MUX_CLKCMU_ISP_VRA_USER, 4, 1),
};

static const struct samsung_div_clock isp_div_clks[] __initconst = {
	DIV(CLK_DOUT_ISP_BUSP, "dout_isp_busp", "mout_isp_bus_user",
	    CLK_CON_DIV_DIV_CLK_ISP_BUSP, 0, 2),
};

static const struct samsung_gate_clock isp_gate_clks[] __initconst = {
	GATE(CLK_GOUT_ISP_CMU_ISP_PCLK, "gout_isp_cmu_isp_pclk",
	     "dout_isp_busp", CLK_CON_GAT_CLK_BLK_ISP_CMU_ISP_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_ISP_GDC_ACLK, "gout_isp_gdc_aclk", "mout_isp_gdc_user",
	     CLK_CON_GAT_GOUT_ISP_GDC_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_ISP_ISP_ACLK, "gout_isp_isp_aclk", "mout_isp_bus_user",
	     CLK_CON_GAT_GOUT_ISP_ISP_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_ISP_MCSC_ACLK, "gout_isp_mcsc_aclk", "mout_isp_bus_user",
	     CLK_CON_GAT_GOUT_ISP_MCSC_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_ISP_SMMU_ISP0_CLK, "gout_isp_smmu_isp0_clk",
	     "mout_isp_bus_user", CLK_CON_GAT_GOUT_ISP_SMMU_ISP0_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_ISP_SMMU_ISP1_CLK, "gout_isp_smmu_isp1_clk",
	     "mout_isp_bus_user", CLK_CON_GAT_GOUT_ISP_SMMU_ISP1_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_ISP_VRA_ACLK, "gout_isp_vra_aclk", "mout_isp_vra_user",
	     CLK_CON_GAT_GOUT_ISP_VRA_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_ISP_SYSREG_PCLK, "gout_isp_sysreg_pclk", "dout_isp_busp",
	     CLK_CON_GAT_GOUT_ISP_SYSREG_PCLK, 21, CLK_IGNORE_UNUSED, 0),
};

static const struct samsung_cmu_info isp_cmu_info __initconst = {
	.mux_clks		= isp_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(isp_mux_clks),
	.div_clks		= isp_div_clks,
	.nr_div_clks		= ARRAY_SIZE(isp_div_clks),
	.gate_clks		= isp_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(isp_gate_clks),
	.nr_clk_ids		= CLKS_NR_ISP,
	.clk_regs		= isp_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(isp_clk_regs),
	.clk_name		= "bus",
};

/* ---- CMU_MFC ------------------------------------------------------------- */

/* Register Offset definitions for CMU_MFC (0x12c00000) */
#define PLL_CON0_MUX_CLKCMU_MFC_MFC_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_MFC_WFD_USER	0x0120
#define CLK_CON_DIV_DIV_CLK_MFC_BUSP		0x1800
#define CLK_CON_GAT_CLK_BLK_MFC_CMU_MFC_PCLK	0x2000
#define CLK_CON_GAT_GOUT_MFC_MFC_ACLK		0x203c
#define CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD0_CLK	0x2070
#define CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD1_CLK	0x2074
#define CLK_CON_GAT_GOUT_MFC_SYSREG_PCLK	0x2078
#define CLK_CON_GAT_GOUT_MFC_WFD_ACLK		0x207c

static const unsigned long mfc_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_MFC_MFC_USER,
	PLL_CON0_MUX_CLKCMU_MFC_WFD_USER,
	CLK_CON_DIV_DIV_CLK_MFC_BUSP,
	CLK_CON_GAT_CLK_BLK_MFC_CMU_MFC_PCLK,
	CLK_CON_GAT_GOUT_MFC_MFC_ACLK,
	CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD0_CLK,
	CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD1_CLK,
	CLK_CON_GAT_GOUT_MFC_SYSREG_PCLK,
	CLK_CON_GAT_GOUT_MFC_WFD_ACLK,
};

/* List of parent clocks for Muxes in CMU_MFC */
PNAME(mout_mfc_mfc_user_p)	= { "oscclk", "dout_mfc_mfc" };
PNAME(mout_mfc_wfd_user_p)	= { "oscclk", "dout_mfc_wfd" };

static const struct samsung_mux_clock mfc_mux_clks[] __initconst = {
	MUX(CLK_MOUT_MFC_MFC_USER, "mout_mfc_mfc_user", mout_mfc_mfc_user_p,
	    PLL_CON0_MUX_CLKCMU_MFC_MFC_USER, 4, 1),
	MUX(CLK_MOUT_MFC_WFD_USER, "mout_mfc_wfd_user", mout_mfc_wfd_user_p,
	    PLL_CON0_MUX_CLKCMU_MFC_WFD_USER, 4, 1),
};

static const struct samsung_div_clock mfc_div_clks[] __initconst = {
	DIV(CLK_DOUT_MFC_BUSP, "dout_mfc_busp", "mout_mfc_mfc_user",
	    CLK_CON_DIV_DIV_CLK_MFC_BUSP, 0, 3),
};

static const struct samsung_gate_clock mfc_gate_clks[] __initconst = {
	GATE(CLK_GOUT_MFC_CMU_MFC_PCLK, "gout_mfc_cmu_mfc_pclk",
	     "dout_mfc_busp", CLK_CON_GAT_CLK_BLK_MFC_CMU_MFC_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_MFC_ACLK, "gout_mfc_aclk", "mout_mfc_mfc_user",
	     CLK_CON_GAT_GOUT_MFC_MFC_ACLK, 21, 0, 0),
	GATE(CLK_GOUT_MFC_SYSMMU_MFCD0_CLK, "gout_mfc_sysmmu_mfcd0_clk",
	     "mout_mfc_mfc_user", CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD0_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_MFC_SYSMMU_MFCD1_CLK, "gout_mfc_sysmmu_mfcd1_clk",
	     "mout_mfc_mfc_user", CLK_CON_GAT_GOUT_MFC_SYSMMU_MFCD1_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_MFC_SYSREG_PCLK, "gout_mfc_sysreg_pclk", "dout_mfc_busp",
	     CLK_CON_GAT_GOUT_MFC_SYSREG_PCLK, 21, CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_MFC_WFD_ACLK, "gout_mfc_wfd_aclk", "mout_mfc_wfd_user",
	     CLK_CON_GAT_GOUT_MFC_WFD_ACLK, 21, 0, 0),
};

static const struct samsung_cmu_info mfc_cmu_info __initconst = {
	.mux_clks		= mfc_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(mfc_mux_clks),
	.div_clks		= mfc_div_clks,
	.nr_div_clks		= ARRAY_SIZE(mfc_div_clks),
	.gate_clks		= mfc_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(mfc_gate_clks),
	.nr_clk_ids		= CLKS_NR_MFC,
	.clk_regs		= mfc_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(mfc_clk_regs),
	.clk_name		= "mfc",
};

/* ---- CMU_PERI ------------------------------------------------------------ */

/* Register Offset definitions for CMU_PERI (0x10030000) */
#define PLL_CON0_MUX_CLKCMU_PERI_BUS_USER	0x0100
#define PLL_CON0_MUX_CLKCMU_PERI_IP_USER	0x0120
#define PLL_CON0_MUX_CLKCMU_PERI_UART_USER	0x0140
#define CLK_CON_DIV_DIV_CLK_PERI_I2C		0x1800
#define CLK_CON_DIV_DIV_CLK_PERI_SPI0		0x1804
#define CLK_CON_DIV_DIV_CLK_PERI_SPI1		0x1808
#define CLK_CON_DIV_DIV_CLK_PERI_SPI2		0x180c
#define CLK_CON_DIV_DIV_CLK_PERI_USI_I2C	0x1814
#define CLK_CON_DIV_DIV_CLK_PERI_USI_USI	0x1818
#define CLK_CON_GAT_CLK_BLK_PERI_CMU_PERI_PCLK	0x2000
#define CLK_CON_GAT_GATE_CLK_PERI_I2C		0x2008
#define CLK_CON_GAT_GATE_CLK_PERI_SPI0		0x200c
#define CLK_CON_GAT_GATE_CLK_PERI_SPI1		0x2010
#define CLK_CON_GAT_GATE_CLK_PERI_SPI2		0x2014
#define CLK_CON_GAT_GATE_CLK_PERI_USI_I2C	0x2018
#define CLK_CON_GAT_GATE_CLK_PERI_USI_USI	0x201c
#define CLK_CON_GAT_GOUT_PERI_TMU_PCLK		0x2024
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_0_IPCLK	0x2028
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_0_PCLK	0x202c
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_1_IPCLK	0x2030
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_1_PCLK	0x2034
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_2_IPCLK	0x2038
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_2_PCLK	0x203c
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_3_IPCLK	0x2040
#define CLK_CON_GAT_GOUT_PERI_CAMI2C_3_PCLK	0x2044
#define CLK_CON_GAT_GOUT_PERI_GPIO_PCLK		0x2048
#define CLK_CON_GAT_GOUT_PERI_I2C_0_PCLK	0x204c
#define CLK_CON_GAT_GOUT_PERI_I2C_1_PCLK	0x2050
#define CLK_CON_GAT_GOUT_PERI_I2C_2_PCLK	0x2054
#define CLK_CON_GAT_GOUT_PERI_I2C_3_PCLK	0x2058
#define CLK_CON_GAT_GOUT_PERI_I2C_4_PCLK	0x205c
#define CLK_CON_GAT_GOUT_PERI_I2C_5_PCLK	0x2060
#define CLK_CON_GAT_GOUT_PERI_I2C_6_PCLK	0x2064
#define CLK_CON_GAT_GOUT_PERI_MCT_PCLK		0x206c
#define CLK_CON_GAT_GOUT_PERI_OTP_CON_TOP_PCLK	0x2070
#define CLK_CON_GAT_GOUT_PERI_PWM_MOTOR_PCLK	0x2074
#define CLK_CON_GAT_GOUT_PERI_SPI_0_IPCLK	0x2098
#define CLK_CON_GAT_GOUT_PERI_SPI_0_PCLK	0x209c
#define CLK_CON_GAT_GOUT_PERI_SPI_1_IPCLK	0x20a0
#define CLK_CON_GAT_GOUT_PERI_SPI_1_PCLK	0x20a4
#define CLK_CON_GAT_GOUT_PERI_SPI_2_IPCLK	0x20a8
#define CLK_CON_GAT_GOUT_PERI_SPI_2_PCLK	0x20ac
#define CLK_CON_GAT_GOUT_PERI_SYSREG_PCLK	0x20b0
#define CLK_CON_GAT_GOUT_PERI_UART_IPCLK	0x20b4
#define CLK_CON_GAT_GOUT_PERI_UART_PCLK		0x20b8
#define CLK_CON_GAT_GOUT_PERI_USI00_I2C_IPCLK	0x20bc
#define CLK_CON_GAT_GOUT_PERI_USI00_I2C_PCLK	0x20c0
#define CLK_CON_GAT_GOUT_PERI_USI00_USI_IPCLK	0x20c4
#define CLK_CON_GAT_GOUT_PERI_USI00_USI_PCLK	0x20c8
#define CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER0_PCLK	0x20cc
#define CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER1_PCLK	0x20d0

static const unsigned long peri_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_PERI_BUS_USER,
	PLL_CON0_MUX_CLKCMU_PERI_IP_USER,
	PLL_CON0_MUX_CLKCMU_PERI_UART_USER,
	CLK_CON_DIV_DIV_CLK_PERI_I2C,
	CLK_CON_DIV_DIV_CLK_PERI_SPI0,
	CLK_CON_DIV_DIV_CLK_PERI_SPI1,
	CLK_CON_DIV_DIV_CLK_PERI_SPI2,
	CLK_CON_DIV_DIV_CLK_PERI_USI_I2C,
	CLK_CON_DIV_DIV_CLK_PERI_USI_USI,
	CLK_CON_GAT_CLK_BLK_PERI_CMU_PERI_PCLK,
	CLK_CON_GAT_GATE_CLK_PERI_I2C,
	CLK_CON_GAT_GATE_CLK_PERI_SPI0,
	CLK_CON_GAT_GATE_CLK_PERI_SPI1,
	CLK_CON_GAT_GATE_CLK_PERI_SPI2,
	CLK_CON_GAT_GATE_CLK_PERI_USI_I2C,
	CLK_CON_GAT_GATE_CLK_PERI_USI_USI,
	CLK_CON_GAT_GOUT_PERI_TMU_PCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_0_IPCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_0_PCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_1_IPCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_1_PCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_2_IPCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_2_PCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_3_IPCLK,
	CLK_CON_GAT_GOUT_PERI_CAMI2C_3_PCLK,
	CLK_CON_GAT_GOUT_PERI_GPIO_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_0_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_1_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_2_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_3_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_4_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_5_PCLK,
	CLK_CON_GAT_GOUT_PERI_I2C_6_PCLK,
	CLK_CON_GAT_GOUT_PERI_MCT_PCLK,
	CLK_CON_GAT_GOUT_PERI_OTP_CON_TOP_PCLK,
	CLK_CON_GAT_GOUT_PERI_PWM_MOTOR_PCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_0_IPCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_0_PCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_1_IPCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_1_PCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_2_IPCLK,
	CLK_CON_GAT_GOUT_PERI_SPI_2_PCLK,
	CLK_CON_GAT_GOUT_PERI_SYSREG_PCLK,
	CLK_CON_GAT_GOUT_PERI_UART_IPCLK,
	CLK_CON_GAT_GOUT_PERI_UART_PCLK,
	CLK_CON_GAT_GOUT_PERI_USI00_I2C_IPCLK,
	CLK_CON_GAT_GOUT_PERI_USI00_I2C_PCLK,
	CLK_CON_GAT_GOUT_PERI_USI00_USI_IPCLK,
	CLK_CON_GAT_GOUT_PERI_USI00_USI_PCLK,
	CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER0_PCLK,
	CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER1_PCLK,
};

/* List of parent clocks for Muxes in CMU_PERI */
PNAME(mout_peri_bus_user_p)	= { "oscclk", "dout_peri_bus" };
PNAME(mout_peri_ip_user_p)	= { "oscclk", "dout_peri_ip" };
PNAME(mout_peri_uart_user_p)	= { "oscclk", "dout_peri_uart" };

static const struct samsung_mux_clock peri_mux_clks[] __initconst = {
	MUX(CLK_MOUT_PERI_BUS_USER, "mout_peri_bus_user", mout_peri_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_PERI_BUS_USER, 4, 1),
	MUX_F(CLK_MOUT_PERI_IP_USER, "mout_peri_ip_user", mout_peri_ip_user_p,
	      PLL_CON0_MUX_CLKCMU_PERI_IP_USER, 4, 1, CLK_SET_RATE_PARENT, 0),
	MUX_F(CLK_MOUT_PERI_UART_USER, "mout_peri_uart_user",
	      mout_peri_uart_user_p, PLL_CON0_MUX_CLKCMU_PERI_UART_USER, 4, 1,
	      CLK_SET_RATE_PARENT, 0),
};

static const struct samsung_div_clock peri_div_clks[] __initconst = {
	DIV_F(CLK_DOUT_PERI_I2C, "dout_peri_i2c", "gout_peri_i2c_gate",
	      CLK_CON_DIV_DIV_CLK_PERI_I2C, 0, 4, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_SPI0, "dout_peri_spi0", "gout_peri_spi0_gate",
	      CLK_CON_DIV_DIV_CLK_PERI_SPI0, 0, 8, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_SPI1, "dout_peri_spi1", "gout_peri_spi1_gate",
	      CLK_CON_DIV_DIV_CLK_PERI_SPI1, 0, 8, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_SPI2, "dout_peri_spi2", "gout_peri_spi2_gate",
	      CLK_CON_DIV_DIV_CLK_PERI_SPI2, 0, 8, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_USI_I2C, "dout_peri_usi_i2c",
	      "gout_peri_usi_i2c_gate", CLK_CON_DIV_DIV_CLK_PERI_USI_I2C,
	      0, 4, CLK_SET_RATE_PARENT, 0),
	DIV_F(CLK_DOUT_PERI_USI_USI, "dout_peri_usi_usi",
	      "gout_peri_usi_usi_gate", CLK_CON_DIV_DIV_CLK_PERI_USI_USI,
	      0, 8, CLK_SET_RATE_PARENT, 0),
};

static const struct samsung_gate_clock peri_gate_clks[] __initconst = {
	GATE(CLK_GOUT_PERI_CMU_PERI_PCLK, "gout_peri_cmu_peri_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_CLK_BLK_PERI_CMU_PERI_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_PERI_I2C_GATE, "gout_peri_i2c_gate", "mout_peri_ip_user",
	     CLK_CON_GAT_GATE_CLK_PERI_I2C, 21, CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI0_GATE, "gout_peri_spi0_gate",
	     "mout_peri_ip_user", CLK_CON_GAT_GATE_CLK_PERI_SPI0, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI1_GATE, "gout_peri_spi1_gate",
	     "mout_peri_ip_user", CLK_CON_GAT_GATE_CLK_PERI_SPI1, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI2_GATE, "gout_peri_spi2_gate",
	     "mout_peri_ip_user", CLK_CON_GAT_GATE_CLK_PERI_SPI2, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_USI_I2C_GATE, "gout_peri_usi_i2c_gate",
	     "mout_peri_ip_user", CLK_CON_GAT_GATE_CLK_PERI_USI_I2C, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_USI_USI_GATE, "gout_peri_usi_usi_gate",
	     "mout_peri_ip_user", CLK_CON_GAT_GATE_CLK_PERI_USI_USI, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_TMU_PCLK, "gout_peri_tmu_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_TMU_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_CAMI2C0_IPCLK, "gout_peri_cami2c0_ipclk",
	     "dout_peri_i2c", CLK_CON_GAT_GOUT_PERI_CAMI2C_0_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_CAMI2C0_PCLK, "gout_peri_cami2c0_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_CAMI2C_0_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_CAMI2C1_IPCLK, "gout_peri_cami2c1_ipclk",
	     "dout_peri_i2c", CLK_CON_GAT_GOUT_PERI_CAMI2C_1_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_CAMI2C1_PCLK, "gout_peri_cami2c1_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_CAMI2C_1_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_CAMI2C2_IPCLK, "gout_peri_cami2c2_ipclk",
	     "dout_peri_i2c", CLK_CON_GAT_GOUT_PERI_CAMI2C_2_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_CAMI2C2_PCLK, "gout_peri_cami2c2_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_CAMI2C_2_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_CAMI2C3_IPCLK, "gout_peri_cami2c3_ipclk",
	     "dout_peri_i2c", CLK_CON_GAT_GOUT_PERI_CAMI2C_3_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_CAMI2C3_PCLK, "gout_peri_cami2c3_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_CAMI2C_3_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_GPIO_PCLK, "gout_peri_gpio_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_GPIO_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_PERI_I2C0_PCLK, "gout_peri_i2c0_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_0_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C1_PCLK, "gout_peri_i2c1_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_1_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C2_PCLK, "gout_peri_i2c2_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_2_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C3_PCLK, "gout_peri_i2c3_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_3_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C4_PCLK, "gout_peri_i2c4_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_4_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C5_PCLK, "gout_peri_i2c5_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_5_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_I2C6_PCLK, "gout_peri_i2c6_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_I2C_6_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_MCT_PCLK, "gout_peri_mct_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_MCT_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_OTP_CON_TOP_PCLK, "gout_peri_otp_con_top_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_OTP_CON_TOP_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_PWM_MOTOR_PCLK, "gout_peri_pwm_motor_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_PWM_MOTOR_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_SPI0_IPCLK, "gout_peri_spi0_ipclk",
	     "dout_peri_spi0", CLK_CON_GAT_GOUT_PERI_SPI_0_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI0_PCLK, "gout_peri_spi0_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_SPI_0_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_SPI1_IPCLK, "gout_peri_spi1_ipclk",
	     "dout_peri_spi1", CLK_CON_GAT_GOUT_PERI_SPI_1_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI1_PCLK, "gout_peri_spi1_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_SPI_1_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_SPI2_IPCLK, "gout_peri_spi2_ipclk",
	     "dout_peri_spi2", CLK_CON_GAT_GOUT_PERI_SPI_2_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_SPI2_PCLK, "gout_peri_spi2_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_SPI_2_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_SYSREG_PCLK, "gout_peri_sysreg_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_SYSREG_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_PERI_UART_IPCLK, "gout_peri_uart_ipclk",
	     "mout_peri_uart_user", CLK_CON_GAT_GOUT_PERI_UART_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_UART_PCLK, "gout_peri_uart_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_UART_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_PERI_USI00_I2C_IPCLK, "gout_peri_usi00_i2c_ipclk",
	     "dout_peri_usi_i2c", CLK_CON_GAT_GOUT_PERI_USI00_I2C_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_USI00_I2C_PCLK, "gout_peri_usi00_i2c_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_USI00_I2C_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_USI00_USI_IPCLK, "gout_peri_usi00_usi_ipclk",
	     "dout_peri_usi_usi", CLK_CON_GAT_GOUT_PERI_USI00_USI_IPCLK, 21,
	     CLK_SET_RATE_PARENT, 0),
	GATE(CLK_GOUT_PERI_USI00_USI_PCLK, "gout_peri_usi00_usi_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_USI00_USI_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_WDT_CLUSTER0_PCLK, "gout_peri_wdt_cluster0_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER0_PCLK,
	     21, 0, 0),
	GATE(CLK_GOUT_PERI_WDT_CLUSTER1_PCLK, "gout_peri_wdt_cluster1_pclk",
	     "mout_peri_bus_user", CLK_CON_GAT_GOUT_PERI_WDT_CLUSTER1_PCLK,
	     21, 0, 0),
};

static const struct samsung_cmu_info peri_cmu_info __initconst = {
	.mux_clks		= peri_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(peri_mux_clks),
	.div_clks		= peri_div_clks,
	.nr_div_clks		= ARRAY_SIZE(peri_div_clks),
	.gate_clks		= peri_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(peri_gate_clks),
	.nr_clk_ids		= CLKS_NR_PERI,
	.clk_regs		= peri_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(peri_clk_regs),
	.clk_name		= "bus",
};

static void __init exynos9610_cmu_peri_init(struct device_node *np)
{
	exynos_arm64_register_cmu(NULL, np, &peri_cmu_info);
}

CLK_OF_DECLARE(exynos9610_cmu_peri, "samsung,exynos9610-cmu-peri",
	       exynos9610_cmu_peri_init);

/* ---- CMU_USB ------------------------------------------------------------- */

/* Register Offset definitions for CMU_USB (0x13030000) */
#define PLL_CON0_MUX_CLKCMU_USB_BUS_USER		0x0100
#define PLL_CON0_MUX_CLKCMU_USB_DPGTC_USER		0x0120
#define PLL_CON0_MUX_CLKCMU_USB_USB30DRD_USER		0x0140
#define CLK_CON_GAT_CLK_BLK_USB_CMU_USB_PCLK		0x2004
#define CLK_CON_GAT_GOUT_USB_DP_LINK_DP_GTC_CLK		0x2010
#define CLK_CON_GAT_GOUT_USB_DP_LINK_PCLK		0x2014
#define CLK_CON_GAT_GOUT_USB_SYSREG_PCLK		0x2030
#define CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_20	0x2034
#define CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_0	0x2038
#define CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_1	0x203c
#define CLK_CON_GAT_GOUT_USB_USB30DRD_BUS_CLK_EARLY	0x2040
#define CLK_CON_GAT_GOUT_USB_USB30DRD_REF_CLK		0x2044

static const unsigned long usb_clk_regs[] __initconst = {
	PLL_CON0_MUX_CLKCMU_USB_BUS_USER,
	PLL_CON0_MUX_CLKCMU_USB_DPGTC_USER,
	PLL_CON0_MUX_CLKCMU_USB_USB30DRD_USER,
	CLK_CON_GAT_CLK_BLK_USB_CMU_USB_PCLK,
	CLK_CON_GAT_GOUT_USB_DP_LINK_DP_GTC_CLK,
	CLK_CON_GAT_GOUT_USB_DP_LINK_PCLK,
	CLK_CON_GAT_GOUT_USB_SYSREG_PCLK,
	CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_20,
	CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_0,
	CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_1,
	CLK_CON_GAT_GOUT_USB_USB30DRD_BUS_CLK_EARLY,
	CLK_CON_GAT_GOUT_USB_USB30DRD_REF_CLK,
};

/* List of parent clocks for Muxes in CMU_USB */
PNAME(mout_usb_bus_user_p)	= { "oscclk", "dout_usb_bus" };
PNAME(mout_usb_dpgtc_user_p)	= { "oscclk", "dout_usb_dpgtc" };
PNAME(mout_usb_usb30drd_user_p)	= { "oscclk", "dout_usb_usb30drd" };

static const struct samsung_mux_clock usb_mux_clks[] __initconst = {
	MUX(CLK_MOUT_USB_BUS_USER, "mout_usb_bus_user", mout_usb_bus_user_p,
	    PLL_CON0_MUX_CLKCMU_USB_BUS_USER, 4, 1),
	MUX(CLK_MOUT_USB_DPGTC_USER, "mout_usb_dpgtc_user",
	    mout_usb_dpgtc_user_p, PLL_CON0_MUX_CLKCMU_USB_DPGTC_USER, 4, 1),
	MUX_F(CLK_MOUT_USB_USB30DRD_USER, "mout_usb_usb30drd_user",
	      mout_usb_usb30drd_user_p, PLL_CON0_MUX_CLKCMU_USB_USB30DRD_USER,
	      4, 1, CLK_SET_RATE_PARENT, 0),
};

static const struct samsung_gate_clock usb_gate_clks[] __initconst = {
	GATE(CLK_GOUT_USB_CMU_USB_PCLK, "gout_usb_cmu_usb_pclk",
	     "mout_usb_bus_user", CLK_CON_GAT_CLK_BLK_USB_CMU_USB_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_USB_DP_LINK_DP_GTC_CLK, "gout_usb_dp_link_dp_gtc_clk",
	     "mout_usb_dpgtc_user", CLK_CON_GAT_GOUT_USB_DP_LINK_DP_GTC_CLK,
	     21, 0, 0),
	GATE(CLK_GOUT_USB_DP_LINK_PCLK, "gout_usb_dp_link_pclk",
	     "mout_usb_bus_user", CLK_CON_GAT_GOUT_USB_DP_LINK_PCLK, 21, 0, 0),
	GATE(CLK_GOUT_USB_SYSREG_PCLK, "gout_usb_sysreg_pclk",
	     "mout_usb_bus_user", CLK_CON_GAT_GOUT_USB_SYSREG_PCLK, 21,
	     CLK_IGNORE_UNUSED, 0),
	GATE(CLK_GOUT_USB_USB30DRD_ACLK_PHYCTRL_20,
	     "gout_usb_usb30drd_aclk_phyctrl_20", "mout_usb_bus_user",
	     CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_20, 21, 0, 0),
	GATE(CLK_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_0,
	     "gout_usb_usb30drd_aclk_phyctrl_30_0", "mout_usb_bus_user",
	     CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_0, 21, 0, 0),
	GATE(CLK_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_1,
	     "gout_usb_usb30drd_aclk_phyctrl_30_1", "mout_usb_bus_user",
	     CLK_CON_GAT_GOUT_USB_USB30DRD_ACLK_PHYCTRL_30_1, 21, 0, 0),
	GATE(CLK_GOUT_USB_USB30DRD_BUS_CLK_EARLY,
	     "gout_usb_usb30drd_bus_clk_early", "mout_usb_bus_user",
	     CLK_CON_GAT_GOUT_USB_USB30DRD_BUS_CLK_EARLY, 21, 0, 0),
	GATE(CLK_GOUT_USB_USB30DRD_REF_CLK, "gout_usb_usb30drd_ref_clk",
	     "mout_usb_usb30drd_user", CLK_CON_GAT_GOUT_USB_USB30DRD_REF_CLK,
	     21, CLK_SET_RATE_PARENT, 0),
};

static const struct samsung_cmu_info usb_cmu_info __initconst = {
	.mux_clks		= usb_mux_clks,
	.nr_mux_clks		= ARRAY_SIZE(usb_mux_clks),
	.gate_clks		= usb_gate_clks,
	.nr_gate_clks		= ARRAY_SIZE(usb_gate_clks),
	.nr_clk_ids		= CLKS_NR_USB,
	.clk_regs		= usb_clk_regs,
	.nr_clk_regs		= ARRAY_SIZE(usb_clk_regs),
	.clk_name		= "bus",
};

/* ---- platform_driver ----------------------------------------------------- */

static int __init exynos9610_cmu_probe(struct platform_device *pdev)
{
	const struct samsung_cmu_info *info;
	struct device *dev = &pdev->dev;
	struct clk *mscl;
	int ret = 0;

	if (dev->pm_domain) {
		pm_runtime_enable(dev);
		ret = pm_runtime_get_sync(dev);
		pr_info("exynos9610_cmu_probe: %pOF pm_runtime_get_sync=%d\n",
			dev->of_node, ret);
		ret = 0;
	}

	mscl = devm_clk_get_optional_enabled(dev, "mscl");
	if (IS_ERR(mscl)) {
		ret = PTR_ERR(mscl);
		goto out_pm_put;
	}

	info = of_device_get_match_data(dev);
	if (info == &cam_cmu_info || info == &isp_cmu_info) {
		struct clk_hw_onecell_data *clk_data;
		struct clk *bus = devm_clk_get_enabled(dev, "bus");
		unsigned int i;

		if (IS_ERR(bus)) {
			ret = PTR_ERR(bus);
			goto out_pm_put;
		}

		clk_data = devm_kzalloc(dev, struct_size(clk_data, hws, info->nr_clk_ids),
					GFP_KERNEL);
		if (!clk_data) {
			ret = -ENOMEM;
			goto out_pm_put;
		}

		clk_data->num = info->nr_clk_ids;
		for (i = 0; i < info->nr_clk_ids; i++) {
			char *name = devm_kasprintf(dev, GFP_KERNEL, "%s_clk_%u",
					info == &cam_cmu_info ? "cam" : "isp", i);
			clk_data->hws[i] = clk_hw_register_fixed_rate(dev,
				name ?: "hwacg_clk", NULL, 0, 400000000);
		}

		ret = of_clk_add_hw_provider(dev->of_node, of_clk_hw_onecell_get, clk_data);
	} else {
		exynos_arm64_register_cmu(dev, dev->of_node, info);
	}

out_pm_put:
	if (dev->pm_domain)
		pm_runtime_put(dev);

	return ret;
}

static const struct of_device_id exynos9610_cmu_of_match[] = {
	{
		.compatible = "samsung,exynos9610-cmu-apm",
		.data = &apm_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-cam",
		.data = &cam_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-cmgp",
		.data = &cmgp_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-core",
		.data = &core_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-dispaud",
		.data = &dispaud_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-fsys",
		.data = &fsys_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-g2d",
		.data = &g2d_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-g3d",
		.data = &g3d_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-isp",
		.data = &isp_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-mfc",
		.data = &mfc_cmu_info,
	}, {
		.compatible = "samsung,exynos9610-cmu-usb",
		.data = &usb_cmu_info,
	}, {
	},
};

static struct platform_driver exynos9610_cmu_driver __refdata = {
	.driver	= {
		.name = "exynos9610-cmu",
		.of_match_table = exynos9610_cmu_of_match,
		.suppress_bind_attrs = true,
	},
	.probe = exynos9610_cmu_probe,
};

static int __init exynos9610_cmu_init(void)
{
	return platform_driver_register(&exynos9610_cmu_driver);
}
core_initcall(exynos9610_cmu_init);
