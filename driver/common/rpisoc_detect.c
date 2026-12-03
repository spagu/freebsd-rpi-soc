/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Finding the board and mapping blocks by physical address.  See
 * rpisoc_detect.h.  Under the Pi 5's UEFI firmware FreeBSD has no
 * device tree and the ACPI tables list none of these blocks, so there
 * is no bus resource to ask for: the blocks are mapped by address.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "rpisoc_detect.h"

static bool
rpisocRootCompatible(const char *compat, void *arg)
{
	phandle_t root = *(phandle_t *)arg;

	return (ofw_bus_node_is_compatible(root, compat) != 0);
}

const struct rpisocProfile *
rpisocDetect(void)
{
	const struct rpisocProfile *profile;
	phandle_t root;
	char *product;

	product = kern_getenv("smbios.system.product");
	profile = rpisocProfileBySmbios(product);
	if (product != NULL)
		freeenv(product);
	if (profile != NULL)
		return (profile);

	root = OF_finddevice("/");
	if (root == -1)
		return (NULL);
	return (rpisocProfileByFdt(rpisocRootCompatible, &root));
}

volatile uint32_t *
rpisocMap(uint64_t paddr)
{
	vm_paddr_t page = trunc_page(paddr);
	char *va;

	va = pmap_mapdev_attr(page, RPISOC_BLOCK_SIZE + (paddr - page),
	    VM_MEMATTR_DEVICE);
	if (va == NULL)
		return (NULL);
	return ((volatile uint32_t *)(va + (paddr - page)));
}

void
rpisocUnmap(volatile uint32_t *regs, uint64_t paddr)
{
	vm_paddr_t page = trunc_page(paddr);

	if (regs == NULL)
		return;
	pmap_unmapdev(__DEVOLATILE(char *, regs) - (paddr - page),
	    RPISOC_BLOCK_SIZE + (paddr - page));
}
