// SPDX-License-Identifier: GPL-2.0
#include <linux/export.h>
#include <linux/memblock.h>
#include <linux/sizes.h>
#include <linux/vmalloc.h>
#include "fimc-is-config.h"
#include "fimc-is-hw-chain.h"
#include "fimc-is-binary.h"

struct vm_struct fimc_is_lib_vm;
EXPORT_SYMBOL_GPL(fimc_is_lib_vm);

struct vm_struct fimc_is_heap_vm;
EXPORT_SYMBOL_GPL(fimc_is_heap_vm);

struct vm_struct fimc_is_heap_rta_vm;
EXPORT_SYMBOL_GPL(fimc_is_heap_rta_vm);

static int __init fimc_is_lib_mem_alloc(char *str)
{
	unsigned long addr = 0;

	if (kstrtoul(str, 0, &addr) || !addr) {
		pr_warn("[@]invalid fimc-is library memory address, use default\n");
		addr = __LIB_START;
	}

	if (addr != __LIB_START)
		pr_warn("[@]use different address [reserve-fimc=0x%lx default:0x%lx]\n",
			addr, (unsigned long)__LIB_START);

	fimc_is_lib_vm.phys_addr = memblock_phys_alloc(LIB_SIZE, SZ_2M);
	fimc_is_lib_vm.addr = (void *)addr;
	fimc_is_lib_vm.size = LIB_SIZE + PAGE_SIZE;
	vm_area_add_early(&fimc_is_lib_vm);

	pr_info("[@]fimc-is library memory: 0x%lx (phys %pa size 0x%x)\n",
		addr, &fimc_is_lib_vm.phys_addr, (unsigned int)LIB_SIZE);

	fimc_is_heap_vm.addr = (void *)HEAP_START;
	fimc_is_heap_vm.size = HEAP_SIZE + PAGE_SIZE;
	vm_area_add_early(&fimc_is_heap_vm);

	fimc_is_heap_rta_vm.addr = (void *)HEAP_RTA_START;
	fimc_is_heap_rta_vm.size = HEAP_RTA_SIZE + PAGE_SIZE;
	vm_area_add_early(&fimc_is_heap_rta_vm);

	return 0;
}
__setup("reserve-fimc=", fimc_is_lib_mem_alloc);
