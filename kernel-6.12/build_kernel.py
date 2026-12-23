#!/usr/bin/env python3
"""Build Exynos 9611 6.12 GKI kernel, vendor_dlkm.img, and AnyKernel3 zip."""

import argparse
from datetime import datetime
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

# First-stage modules packed into boot.img ramdisk (storage, buses, early display, core DVFS/thermal).
FIRST_STAGE_MODULES = [
    "ufs-exynos.ko",
    "phy-exynos-ufs.ko",
    "dw_mmc-exynos.ko",
    "dwc3-exynos.ko",
    "roles.ko",
    "dwc3.ko",
    "dwc3-of-simple.ko",
    "xhci-plat-hcd.ko",
    "phy-exynos5-usbdrd.ko",
    "i2c-exynos5.ko",
    "i2c-s3c2410.ko",
    "i2c-speedy.ko",
    "spi-s3c64xx.ko",
    "exynos-usi.ko",
    "exynos9610_tmu.ko",
    "exynos-mailbox.ko",
    "acpm-protocol.ko",
    "s2mpu09-regulator.ko",
    "exynos_chipid.ko",
    "exynos-acpm-dvfs.ko",
    "exynos9610-cpuclk.ko",
    "clk-exynos9610-g3d.ko",
    "clk-exynos-audss.ko",
    "clk-exynos-clkout.ko",
    "exynos9610-devfreq.ko",
    "exynos9610-ufc.ko",
    "exynos9610-g3d-pd.ko",
    "exynos_pm_qos.ko",
    "exynos9610_cpuhp.ko",
    "exynos9610-poweroff.ko",
    "exynos9610-bts.ko",
    "phy-exynos-dp-video.ko",
    "phy-exynos-mipi-video.ko",
    "phy-exynos8895-mipi.ko",
    "drm_kms_helper.ko",
    "exynosdrm.ko",
    "panel-samsung-ea8076.ko",
    "melfas_mss100.ko",
    "rng-core.ko",
    "exynos-trng.ko",
    "arm_smccc_trng.ko",
    "efivarfs.ko",
]

TARGETS = {
    "m31": {
        "defconfig": "exynos9611_m31_defconfig",
        "dtb": "exynos/exynos9611-m31.dtb",
        "dtbo": "exynos/exynos9611-m31.dtbo",
        "dtb_cfg": "build_kernel/configs/dtb/exynos9611-m31.cfg",
        "dtbo_cfg": "build_kernel/configs/dtbo/m31.cfg",
    },
}


class CommandError(Exception):
    pass


def log(msg: str) -> None:
    print(f"[{datetime.now().strftime('%H:%M:%S')}] {msg}", flush=True)


def display_info(info: dict) -> None:
    print("=" * 40)
    for k, v in info.items():
        print(f"{k}={v}")
    print("=" * 40, flush=True)


def run_cmd(cmd, cwd=None, env=None, capture=True):
    try:
        res = subprocess.run(
            cmd,
            cwd=cwd,
            env=env,
            capture_output=capture,
            text=True,
            check=True,
        )
        return res.stdout, res.stderr
    except subprocess.CalledProcessError as e:
        err = e.stderr if capture else ""
        raise CommandError(f"Command failed: {' '.join(map(str, cmd))}\n{err}") from e


def find_toolchain(kernel_dir: Path, explicit: str | None) -> Path:
    candidates = []
    if explicit:
        candidates.append(Path(explicit))
    candidates.extend([
        kernel_dir / "toolchain",
        kernel_dir.parent.parent / "clang",
        kernel_dir.parent / "prebuilts" / "clang" / "host" / "linux-x86" / "clang-r536225",
    ])
    for c in candidates:
        if (c / "bin" / "clang").is_file():
            return c
    raise FileNotFoundError(
        "Could not find clang toolchain. Pass --toolchain=/path/to/clang."
    )


def get_clang_version(clang_bin: Path) -> str:
    _, stderr = run_cmd([str(clang_bin), "-v"])
    m = re.search(r"(.*?clang version \d+(?:\.\d+)*)", stderr)
    return m.group(1) if m else "unknown"


def compute_gki_localversion(kernel_dir: Path, out_dir: Path) -> str:
    constants = (kernel_dir / "build.config.constants").read_text()
    branch = re.search(r"^BRANCH=(android\d+)-", constants, re.M)
    kmi = re.search(r"^KMI_GENERATION=(\d+)", constants, re.M)
    sha, _ = run_cmd(["git", "-C", str(kernel_dir), "rev-parse", "--short=12", "HEAD"])
    cfg = (out_dir / ".config").read_text()
    page = "4k"
    if re.search(r"^CONFIG_ARM64_16K_PAGES=y$", cfg, re.M):
        page = "16k"
    elif re.search(r"^CONFIG_ARM64_64K_PAGES=y$", cfg, re.M):
        page = "64k"
    b = branch.group(1) if branch else "android16"
    k = kmi.group(1) if kmi else "0"
    return f"-{b}-{k}-g{sha.strip()}-{page}"


def flatten_dep_line(line: str) -> str:
    return re.sub(r"[^ :\s]+/([^/ :\s]+\.ko)", r"\1", line)


def stage_and_split_modules(
    kernel_dir: Path,
    out_dir: Path,
    make_common: list[str],
    env: dict,
    work_tmp: Path,
) -> tuple[Path, Path, int, int]:
    modstage = work_tmp / "modstage"
    modstage.mkdir(parents=True, exist_ok=True)

    log("Installing & stripping modules...")
    run_cmd(
        make_common + [f"INSTALL_MOD_PATH={modstage}", "INSTALL_MOD_STRIP=1", "modules_install"],
        cwd=kernel_dir,
        env=env,
    )

    krel, _ = run_cmd(
        ["make", "-s", "-C", str(kernel_dir), f"O={out_dir}", "ARCH=arm64", "kernelrelease"],
        env=env,
    )
    krel = krel.strip()
    moddir = modstage / "lib" / "modules" / krel

    allko = work_tmp / "allko"
    allko.mkdir(parents=True, exist_ok=True)
    for ko in moddir.rglob("*.ko"):
        shutil.copy2(ko, allko / ko.name)

    deproot = work_tmp / "deproot"
    deproot_mod = deproot / "lib" / "modules" / krel
    deproot_mod.mkdir(parents=True, exist_ok=True)
    for ko in allko.glob("*.ko"):
        shutil.copy2(ko, deproot_mod / ko.name)
    for meta in ("modules.order", "modules.builtin", "modules.builtin.modinfo"):
        src = moddir / meta
        if src.is_file():
            shutil.copy2(src, deproot_mod / meta)

    depmod_bin = shutil.which("depmod") or "/usr/sbin/depmod"
    run_cmd([depmod_bin, "-b", str(deproot), krel], env=env)

    full_dep_lines = [
        flatten_dep_line(l) for l in (deproot_mod / "modules.dep").read_text().splitlines()
    ]

    rd_mods = work_tmp / "rd_mods"
    dlkm_mods = work_tmp / "dlkm_mods"
    rd_mods.mkdir(parents=True, exist_ok=True)
    dlkm_mods.mkdir(parents=True, exist_ok=True)

    first_set = set(FIRST_STAGE_MODULES)
    for ko in sorted(allko.glob("*.ko")):
        dest = rd_mods if ko.name in first_set else dlkm_mods
        shutil.copy2(ko, dest / ko.name)

    rd_names = {p.name for p in rd_mods.glob("*.ko")}
    dlkm_names = {p.name for p in dlkm_mods.glob("*.ko")}

    bad = []
    for line in full_dep_lines:
        if ":" not in line:
            continue
        mod, deps = line.split(":", 1)
        mod = mod.strip()
        if mod in rd_names:
            for d in deps.split():
                if d in dlkm_names:
                    bad.append((mod, d))
    if bad:
        raise CommandError(f"First-stage modules depend on vendor_dlkm modules: {bad}")

    for tgt in (rd_mods, dlkm_mods):
        for meta in ("modules.alias", "modules.softdep", "modules.devname"):
            src = deproot_mod / meta
            if src.is_file():
                shutil.copy2(src, tgt / meta)
        names = sorted(p.name for p in tgt.glob("*.ko"))
        (tgt / "modules.load").write_text("\n".join(names) + ("\n" if names else ""))

    rd_dep, dlkm_dep = [], []
    for line in full_dep_lines:
        if ":" not in line:
            continue
        mod, deps = line.split(":", 1)
        mod = mod.strip()
        if mod in rd_names:
            rd_dep.append(line)
        elif mod in dlkm_names:
            kept = [d for d in deps.split() if d in dlkm_names]
            dlkm_dep.append(f"{mod}:{' ' + ' '.join(kept) if kept else ''}")

    (rd_mods / "modules.dep").write_text("\n".join(rd_dep) + ("\n" if rd_dep else ""))
    (dlkm_mods / "modules.dep").write_text("\n".join(dlkm_dep) + ("\n" if dlkm_dep else ""))

    return rd_mods, dlkm_mods, len(rd_names), len(dlkm_names)


def build_vendor_dlkm_img(dlkm_mods: Path, out_img: Path, work_tmp: Path) -> None:
    root = work_tmp / "dlkm_root"
    mod_dir = root / "lib" / "modules"
    mod_dir.mkdir(parents=True, exist_ok=True)
    for f in dlkm_mods.iterdir():
        shutil.copy2(f, mod_dir / f.name)

    if out_img.exists():
        out_img.unlink()
    mkfs = shutil.which("mkfs.erofs")
    if not mkfs:
        raise FileNotFoundError("mkfs.erofs not found in PATH")
    fc_path = work_tmp / "vendor_dlkm_file_contexts"
    fc_path.write_text("/vendor_dlkm(/.*)? u:object_r:vendor_file:s0\n")
    log(f"Building vendor_dlkm.img ({out_img})...")
    run_cmd([
        mkfs, "--quiet", "-zlz4hc,9", "-T", "0",
        "--all-root",
        "--mount-point=/vendor_dlkm",
        f"--file-contexts={fc_path}",
        str(out_img), str(root),
    ])


def create_ak3_zip(
    ak3_dir: Path,
    out_zip: Path,
    image: Path,
    dtb: Path,
    dtbo: Path,
    rd_mods: Path,
    vendor_dlkm_img: Path | None,
) -> None:
    log(f"Creating AnyKernel3 zip: {out_zip}")
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        base_files = [
            "META-INF/com/google/android/update-binary",
            "META-INF/com/google/android/updater-script",
            "tools/ak3-core.sh",
            "tools/busybox",
            "tools/magiskboot",
            "anykernel.sh",
            "version",
        ]
        for rel in base_files:
            zf.write(ak3_dir / rel, arcname=rel)
        zf.write(image, arcname="Image")
        zf.write(dtb, arcname="dtb")
        zf.write(dtbo, arcname="dtbo.img")
        for f in sorted(rd_mods.iterdir()):
            zf.write(f, arcname=f"ramdisk/lib/modules/{f.name}")
        if vendor_dlkm_img and vendor_dlkm_img.is_file():
            zf.write(vendor_dlkm_img, arcname="vendor_dlkm.img")
    log("AnyKernel3 zip complete")


def main() -> None:
    parser = argparse.ArgumentParser(description="Build Exynos 9611 6.12 GKI kernel + vendor_dlkm + AK3 zip")
    parser.add_argument("--target", required=True, choices=sorted(TARGETS.keys()), help="Target device")
    parser.add_argument("--allow-dirty", action="store_true", help="Reuse existing out/ directory")
    parser.add_argument("--out", default=None, help="Output directory (default: ../../out-<target>-gki-6.12)")
    parser.add_argument("--toolchain", default=None, help="Path to clang toolchain root")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="Parallel make jobs")
    parser.add_argument("--no-ak3", action="store_true", help="Skip AnyKernel3 zip creation")
    args = parser.parse_args()

    kernel_dir = Path(__file__).resolve().parent
    t = TARGETS[args.target]
    out_dir = Path(args.out).resolve() if args.out else kernel_dir.parent.parent / f"out-{args.target}-gki-6.12"
    ak3_dir = kernel_dir / "AnyKernel3"
    mkdtbo = kernel_dir / "build_kernel" / "bin" / "mkdtboimg.py"

    if not (ak3_dir / "anykernel.sh").is_file() and not args.no_ak3:
        raise FileNotFoundError(f"Missing {ak3_dir / 'anykernel.sh'}")

    toolchain = find_toolchain(kernel_dir, args.toolchain)
    env = os.environ.copy()
    env["PATH"] = f"{toolchain / 'bin'}{os.pathsep}{env.get('PATH', '')}"

    branch, _ = run_cmd(["git", "-C", str(kernel_dir), "branch", "--show-current"])
    sha, _ = run_cmd(["git", "-C", str(kernel_dir), "rev-parse", "--short", "HEAD"])
    clang_ver = get_clang_version(toolchain / "bin" / "clang")

    display_info({
        "Kernel name": "Everline Kernel (6.12 GKI)",
        "Branch": f"{branch.strip()}/{sha.strip()}",
        "Device": args.target,
        "Toolchain": str(toolchain),
        "Compiler version": clang_ver,
        "Output dir": str(out_dir),
    })

    if out_dir.exists() and not args.allow_dirty:
        log("Cleaning build output...")
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    make_common = [
        "make", "-C", str(kernel_dir), f"O={out_dir}",
        "ARCH=arm64", "CC=clang", "LLVM=1", "LLVM_IAS=1",
        f"-j{args.jobs}",
    ]

    start = datetime.now()
    log(f"Running {t['defconfig']}...")
    run_cmd(make_common + [t["defconfig"]], env=env)

    localver = compute_gki_localversion(kernel_dir, out_dir)
    log(f"Setting CONFIG_LOCALVERSION={localver}")
    run_cmd([
        str(kernel_dir / "scripts" / "config"), "--file", str(out_dir / ".config"),
        "--set-str", "CONFIG_LOCALVERSION", localver,
        "-d", "CONFIG_LOCALVERSION_AUTO",
    ], env=env)
    run_cmd(make_common + ["olddefconfig"], env=env)

    log("Building Image, modules, DTB, DTBO...")
    run_cmd(make_common + ["DTC_FLAGS=-@", "Image", "modules", t["dtb"], t["dtbo"]], env=env)

    dtb_img = out_dir / "arch" / "arm64" / "boot" / f"exynos9611-{args.target}.dtb.img"
    dtbo_img = out_dir / "arch" / "arm64" / "boot" / f"dtbo-{args.target}.img"
    dts_exynos = out_dir / "arch" / "arm64" / "boot" / "dts" / "exynos"

    log("Packing DTB & DTBO images...")
    run_cmd([
        sys.executable, str(mkdtbo), "cfg_create", str(dtb_img),
        str(kernel_dir / t["dtb_cfg"]), "--dtb-dir", str(dts_exynos),
    ], env=env)
    run_cmd([
        sys.executable, str(mkdtbo), "cfg_create", str(dtbo_img),
        str(kernel_dir / t["dtbo_cfg"]), "--dtb-dir", str(dts_exynos),
    ], env=env)

    vendor_dlkm_img = out_dir / "vendor_dlkm.img"
    with tempfile.TemporaryDirectory() as tmp:
        work_tmp = Path(tmp)
        rd_mods, dlkm_mods, n_rd, n_dlkm = stage_and_split_modules(
            kernel_dir, out_dir, make_common, env, work_tmp
        )
        log(f"Split OK: {n_rd} first-stage (ramdisk), {n_dlkm} second-stage (vendor_dlkm)")
        build_vendor_dlkm_img(dlkm_mods, vendor_dlkm_img, work_tmp)

        kver = re.search(
            r'"([^"]+)"', (out_dir / "include" / "generated" / "utsrelease.h").read_text()
        )
        kver_str = kver.group(1) if kver else "unknown"

        zip_path = None
        if not args.no_ak3:
            zip_name = f"Everline-X-{args.target}-{datetime.today().strftime('%d-%m-%Y')}.zip"
            zip_path = out_dir / zip_name
            create_ak3_zip(
                ak3_dir,
                zip_path,
                out_dir / "arch" / "arm64" / "boot" / "Image",
                dtb_img,
                dtbo_img,
                rd_mods,
                vendor_dlkm_img,
            )

    elapsed = (datetime.now() - start).total_seconds()
    info = {
        "Kernel version": kver_str,
        "vendor_dlkm.img": str(vendor_dlkm_img),
        "DTB image": str(dtb_img),
        "DTBO image": str(dtbo_img),
        "Elapsed time": f"{elapsed:.1f}s",
    }
    if zip_path:
        info["AK3 Zip"] = str(zip_path)
    display_info(info)


if __name__ == "__main__":
    try:
        main()
    except (CommandError, FileNotFoundError, AssertionError) as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        print("Build interrupted by user", file=sys.stderr)
        sys.exit(1)
