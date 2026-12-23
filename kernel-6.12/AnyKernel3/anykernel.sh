### AnyKernel3 Ramdisk Mod Script
## osm0sis @ xda-developers

### AnyKernel setup
# global properties
properties() { '
kernel.string=Everline Kernel (6.12 GKI)
do.devicecheck=1
do.modules=0
do.systemless=1
do.cleanup=1
do.cleanuponabort=0
device.name1=a51
device.name2=f41
device.name3=m31s
device.name4=m31
device.name5=m21
device.name6=gta4xl
device.name7=gta4xlwifi
device.name8=m21s
supported.versions=13 - 17
supported.patchlevels=
supported.vendorpatchlevels=
'; } # end properties


### AnyKernel install
## boot files attributes
boot_attributes() {
set_perm_recursive 0 0 755 644 $RAMDISK/*;
set_perm_recursive 0 0 750 750 $RAMDISK/init* $RAMDISK/sbin;
} # end attributes

# boot shell variables
block=/dev/block/platform/13520000.ufs/by-name/boot;
dtboblock=/dev/block/platform/13520000.ufs/by-name/dtbo;
is_slot_device=0;
ramdisk_compression=auto;
patch_vbmeta_flag=auto;

# import functions/variables and setup patching - see for reference (DO NOT REMOVE)
. tools/ak3-core.sh;

# boot install
dump_boot;

if [ -f "$AKHOME/dtb" ]; then
  rm -f "$SPLITIMG/kernel_dtb";
fi;

if [ -d "$AKHOME/ramdisk/lib/modules" ]; then
  ui_print "- Updating first-stage modules in boot ramdisk";
  chmod -R u+w "$RAMDISK/lib/modules" 2>/dev/null;
fi;

for fstab in "$RAMDISK/fstab.exynos9611" "$RAMDISK/first_stage_ramdisk/fstab.exynos9611"; do
  if [ -f "$fstab" ] && ! grep -q '^vendor_dlkm[[:space:]]' "$fstab"; then
    ui_print "- Adding vendor_dlkm entry to $fstab";
    sed -i '/^vendor[[:space:]]/a vendor_dlkm\t/vendor_dlkm\terofs\t\tro\t\t\twait,logical,first_stage_mount,readahead_size_kb=128' "$fstab";
  fi;
done;

ui_print "- Installing kernel";
write_boot;
## end boot install

# vendor_dlkm install (second-stage modules)
if [ -f "$AKHOME/vendor_dlkm.img" ]; then
  if [ -e /dev/block/mapper/vendor_dlkm ]; then
    ui_print "- Flashing vendor_dlkm.img";
    umount /vendor_dlkm 2>/dev/null;
    blockdev --setrw /dev/block/mapper/vendor_dlkm 2>/dev/null;
    dd if="$AKHOME/vendor_dlkm.img" of=/dev/block/mapper/vendor_dlkm bs=4M;
    sync;
  else
    ui_print "! /dev/block/mapper/vendor_dlkm not found, skipping vendor_dlkm flash";
  fi;
fi;

ui_print "Installation Done"
