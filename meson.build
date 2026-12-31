# ==============================================================================
# simpledrm module — Meson build system
# ==============================================================================
#
#   meson setup build-meson --cross-file cross/x86_64-cact-clang.ini \
#       -Dkern_root=../CactKernel-x86_64 -Dlocal_repo=../LocalRepoCactOS-x86_64
#   ninja -C build-meson          # build-meson/simpledrm.cctk
#   ninja -C build-meson stage    # copy into <local_repo>/lib
#
# The .cctk is a single relocatable object (ET_REL) that the kernel's module
# loader maps and relocates, so it is compiled straight to that file instead of
# being archived.
# ==============================================================================

project('simpledrm-mod', 'c',
  meson_version: '>=1.0.0',
  default_options: [
    'c_std=gnu17',
    'warning_level=1',        # -Wall, as in the Makefile
    'buildtype=plain',
  ])

fs = import('fs')
bash = find_program('bash')
cc = meson.get_compiler('c')

src_root = meson.project_source_root()

# Path options are relative to this repo's root unless absolute.
_kern = get_option('kern_root')
kern_root = _kern.startswith('/') ? _kern : src_root / _kern
_local = get_option('local_repo')
local_repo = _local.startswith('/') ? _local : src_root / _local
install_dir = local_repo / 'lib'

# Kernel headers this module compiles against.
mod_includes = [
  kern_root / 'Cact/kernel/sync',
  kern_root / 'Cact/kernel/core',
  kern_root / 'Cact/drivers/video/fb',
  # DRM/KMS core ABI the module drives (drm_drv.h) plus the vendored uapi
  # headers it includes (drm.h, drm_mode.h, drm_fourcc.h) and their
  # linux/types.h + asm/ioctl.h shims.
  kern_root / 'Cact/drivers/gpu/drm',
  kern_root / 'Cact/drivers/gpu/drm/uapi',
]

mod_c_args = [
  '-ffreestanding',
  '-fno-pie',
  '-fno-stack-protector',
  '-nostdlib',
  # The image is relocated in the top-half module window, within ±2 GiB of the
  # kernel, so clang has to assume the kernel code model: calls become 32-bit
  # PC-relative (R_X86_64_PLT32) and symbol references sign-extended 32-bit
  # (R_X86_64_32S).  The default small model emits zero-extended R_X86_64_32
  # and would relocate into the wrong addresses.
  '-mcmodel=kernel',
  # Interrupt handlers run on the interrupted stack; the red zone is not ours.
  '-mno-red-zone',
  # Ring 0: the kernel has not enabled SSE for itself, so clang must not lower
  # struct copies to SSE2 (the same trap the kernel build hits).
  '-mno-mmx',
  '-mno-sse',
  '-mno-sse2',
  '-O2',
]
foreach d : mod_includes
  mod_c_args += '-I' + d
endforeach
mod_c_args += '-I' + src_root

simpledrm_cctk = custom_target('simpledrm.cctk',
  input: 'simpledrm_mod.c',
  output: 'simpledrm.cctk',
  command: cc.cmd_array() + ['-m64'] + mod_c_args +
           ['-MD', '-MF', '@DEPFILE@', '-c', '@INPUT@', '-o', '@OUTPUT@'],
  depfile: 'simpledrm.cctk.d',
  build_by_default: true)

# Meson reserves the name "install" for itself, hence "stage".
run_target('stage',
  command: [bash, '-c', 'set -e; mkdir -p "$1"; cp -f "$2" "$1/simpledrm.cctk"',
            'bash', install_dir, simpledrm_cctk])
