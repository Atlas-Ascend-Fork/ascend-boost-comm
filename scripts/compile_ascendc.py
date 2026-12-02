#!/usr/bin/env python
# -*- coding: UTF-8 -*-
# Copyright (c) 2024 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

import argparse
import concurrent.futures
import json
import os
import re
import stat
import subprocess  # nosec B404
import logging
import sys


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument('--soc', type=str, required=True)
    parser.add_argument('--channel', type=str, required=True)
    parser.add_argument('--srcs', type=str, required=True)
    parser.add_argument('--dst', type=str, required=True)
    parser.add_argument('--code_root', type=str, required=True)
    parser.add_argument('--kernel', type=str, required=True)
    parser.add_argument('--use_msdebug', type=str)
    parser.add_argument('--use_mssanitizer', type=str, required=True)
    parser.add_argument('--no_warning', action='store_true')
    parser.add_argument('--include_directories', type=str, required=False, nargs="+")
    parser.add_argument('--use_ascendc_dump', action='store_true')
    return parser.parse_args()


def check_kernel_name(kernel):
    # kernel 名会作为宏定义名(-D<kernel>=...)与二进制文件名使用, 仅允许合法标识符字符
    if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", kernel) is None:
        logging.error("invalid kernel name: %s, expected pattern [A-Za-z_][A-Za-z0-9_]*", kernel)
        return False
    return True


def gen_compile_cmd(args, dst: str, sub_arch: str, compile_options):
    compile_cmd = [os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'ccec'), '-c']
    if args.use_msdebug == "ON":
        compile_cmd += ['-O0', '-g', '--cce-ignore-always-inline=true']
    else:
        compile_cmd += ['-O2']
    compile_cmd += compile_options
    compile_cmd += [
        args.srcs,
        "--cce-aicore-arch=%s" % sub_arch,
        "--cce-aicore-only",
        "-o",
        dst,
        "-mllvm",
        "-cce-aicore-fp-ceiling=2",
    ]
    if args.use_mssanitizer == "ON" and args.soc in ["ascend310p", "ascend910b"]:
        compile_cmd += [
            "-g",
            "--cce-enable-sanitizer",
            "-mllvm",
            "-cce-aicore-long-call",
            "-mllvm",
            "-cce-aicore-jump-expand=true",
        ]
    compile_cmd += ["-std=c++17"]
    compile_cmd += ["--cce-mask-opt"]
    if args.use_ascendc_dump:
        compile_cmd += ["-mllvm", "-cce-aicore-function-stack-size=0x4000"]
        compile_cmd += ["--cce-long-call=true"]
        compile_cmd += ["-DASCENDC_DUMP=1"]
        compile_cmd += ["-DASCENDC_DEBUG"]
    return compile_cmd


def gen_compile_cmd_v220(args, dst: str, sub_arch: str, compile_options):
    compile_cmd = [os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'ccec'), '-c']
    if args.use_msdebug == "ON":
        compile_cmd += ['-O0', '-g', '--cce-ignore-always-inline=true']
    else:
        compile_cmd += ['-O3']
    compile_cmd += compile_options
    compile_cmd += [
        args.srcs,
        "--cce-aicore-arch=%s" % sub_arch,
        "--cce-aicore-only",
        "-o",
        dst,
        "-mllvm",
        "-cce-aicore-stack-size=0x8000",
        "-mllvm",
        "-cce-aicore-function-stack-size=0x8000",
        "-mllvm",
        "-cce-aicore-record-overflow=true",
        "-mllvm",
        "-cce-aicore-addr-transform",
        "-mllvm",
        "-cce-aicore-dcci-insert-for-scalar=false",
    ]
    if args.use_mssanitizer == "ON":
        compile_cmd += [
            "-g",
            "--cce-enable-sanitizer",
            "-mllvm",
            "-cce-aicore-long-call",
            "-mllvm",
            "-cce-aicore-jump-expand=true",
        ]
    compile_cmd += ["-std=c++17"]
    if args.use_ascendc_dump:
        compile_cmd += ["--cce-long-call=true"]
        compile_cmd += ["-DASCENDC_DUMP=1"]
        compile_cmd += ["-DASCENDC_DEBUG"]
    return compile_cmd


def gen_compile_cmd_v300(args, dst: str, sub_arch: str, compile_options):
    compile_cmd = [os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'ccec'), '-c']
    if args.use_msdebug == "ON":
        compile_cmd += ['-O0', '-g', '--cce-ignore-always-inline=true']
    else:
        compile_cmd += ['-O3']
    compile_cmd += compile_options
    compile_cmd += [
        args.srcs,
        "--cce-aicore-arch=%s" % sub_arch,
        "--cce-aicore-only",
        "-o",
        dst,
        "-mllvm",
        "-cce-aicore-function-stack-size=0x4000",
        "-mllvm",
        "-cce-aicore-addr-transform",
        "-mllvm",
        "--cce-aicore-or-combine=false",
        "-mllvm",
        "-instcombine-code-sinking=false",
        "-mllvm",
        "-cce-aicore-jump-expand=false",
        "-mllvm",
        "-cce-aicore-mask-opt=false",
    ]
    compile_cmd += ["-std=c++17"]
    if args.use_ascendc_dump:
        compile_cmd += ["--cce-long-call=true"]
        compile_cmd += ["-DASCENDC_DUMP=1"]
        compile_cmd += ["-DASCENDC_DEBUG"]
    return compile_cmd


def gen_compile_cmd_c310(args, dst: str, sub_arch: str, compile_options):
    compile_cmd = [os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'bisheng'), '-c']
    compile_cmd += compile_options
    compile_cmd += [
        args.srcs,
        "--cce-aicore-arch=%s" % sub_arch,
        "--cce-aicore-only",
        "-o",
        dst,
        "-mllvm",
        "-cce-aicore-stack-size=0x8000",
        "-mllvm",
        "-cce-aicore-function-stack-size=0x8000",
        "-mllvm",
        "-cce-aicore-record-overflow=true",
        "-mllvm",
        "-cce-aicore-addr-transform",
        "-mllvm",
        "-cce-aicore-jump-expand=true",
        "-mllvm",
        "-cce-aicore-dcci-insert-for-scalar=false",
        "-mllvm",
        "-cce-aicore-dcci-before-kernel-end=false",
    ]
    compile_cmd += ["-std=c++17"]
    return compile_cmd


def gen_fatbin_cmd(args, obj_file: list, dst_file: str):
    compile_cmd = [
        os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'ld.lld'),
        '-m',
        'aicorelinux',
        '-Ttext=0',
    ]
    compile_cmd += obj_file
    compile_cmd += ['-static', '-o', "%s" % dst_file]
    return compile_cmd


def gen_json(args, kernels):
    json_template = {
        "binFileName": "",
        "binFileSuffix": ".o",
        "blockDim": -1,
        "coreType": "",
        "core_type": "",
        "intercoreSync": 0,
        "magic": "",
        "memoryStamping": [],
        "opParaSize": 0,
        "parameters": [],
        "sha256": "",
        "kernelList": [],
        "compileInfo": {},
    }
    json_template["binFileName"] = args.kernel
    for kernel in kernels:
        json_template["kernelList"].append({"kernelName": kernel})
    if args.soc in ("ascend910", "ascend310p", "ascend310b"):
        json_template["coreType"] = "AiCore"
        json_template["core_type"] = "AIC"
        json_template["magic"] = "RT_DEV_BINARY_MAGIC_ELF"
    elif args.channel == "cube":
        json_template["coreType"] = "AiCore"
        json_template["core_type"] = "AIC"
        json_template["magic"] = "RT_DEV_BINARY_MAGIC_ELF_AICUBE"
    elif args.channel == "vector":
        json_template["coreType"] = "VectorCore"
        json_template["core_type"] = "AIV"
        json_template["magic"] = "RT_DEV_BINARY_MAGIC_ELF_AIVEC"
    elif args.channel == "mix":
        json_template["coreType"] = "MIX"
        json_template["core_type"] = "MIX"
        json_template["magic"] = "RT_DEV_BINARY_MAGIC_ELF"

    with os.fdopen(
        os.open(
            os.path.splitext(args.dst)[0] + ".json", os.O_TRUNC | os.O_WRONLY | os.O_CREAT, stat.S_IWUSR | stat.S_IRUSR
        ),
        'w',
    ) as f:
        json.dump(json_template, f, indent=4)


def get_catlass_arch(soc):
    # CATLASS >= 1.2 selects platform tile-copy / BlockMmad via CATLASS_ARCH.
    # Keep aligned with NPU arch generations used by catlass headers.
    catlass_arch_map = {
        "ascend310b": "3002",
        "ascend310p": "2002",
        "ascend910": "1001",
        "ascend910b": "2201",
        "ascend950": "3510",
    }
    return catlass_arch_map.get(soc)


def _query_gxx_include_dirs():
    """Query the system g++ include directories for the C++ standard library.

    ccec (BiSheng clang) detects a GCC installation on its own and resolves
    standard headers such as <cstdint> only when that installation has a
    matching libstdc++ include directory. When the GCC version selected by
    ccec differs from the one the system uses (for example only
    libstdc++-11-dev is installed, while ccec selects the gcc-12 installation),
    compilation fails with 'cstdint' file not found. Use the include paths
    reported by the system g++ instead of depending on a specific distribution
    and GCC version combination.
    """
    for compiler in ("g++", "c++"):
        try:
            result = subprocess.run(  # nosec B603 B607
                [compiler, "-xc++", "-E", "-v", os.devnull],
                check=False,
                shell=False,
                capture_output=True,
                text=True,
            )
        except OSError:
            continue
        if result.returncode != 0:
            continue
        dirs = []
        in_list = False
        for line in result.stderr.splitlines():
            stripped = line.strip()
            if stripped.startswith("#include <...> search starts here"):
                in_list = True
                continue
            if stripped.startswith("End of search list"):
                break
            if in_list and stripped.startswith("/"):
                dirs.append(stripped)
        if dirs:
            return dirs
    return []


def _needs_cxx_std_include(ccec, code_root):
    """Probe whether ccec can resolve <cstdint> on its own.

    Compile a minimal translation unit, and inject the system C++ header
    directories only when that probe fails. Environments where ccec already
    finds libstdc++ are left unchanged, which avoids duplicate headers and
    mixed standard-library versions. The probe directory is isolated by
    process id so parallel make -j compilations do not overwrite each other.
    """
    probe_dir = os.path.join(code_root, "build", "cxx_probe", str(os.getpid()))
    probe_src = os.path.join(probe_dir, "cstdint_probe.cpp")
    probe_obj = os.path.join(probe_dir, "cstdint_probe.o")
    try:
        os.makedirs(probe_dir, exist_ok=True)
        with open(probe_src, "w", encoding="utf-8") as f:
            f.write("#include <cstdint>\nint probe_cstdint() { return 0; }\n")
        result = subprocess.run(  # nosec B603
            [ccec, "-c", probe_src, "-o", probe_obj, "-std=c++17"],
            check=False,
            shell=False,
            capture_output=True,
        )
    except OSError as e:
        logging.debug("cstdint probe skipped: %s", e)
        return []
    if result.returncode == 0:
        return []
    logging.warning(
        "ccec cannot resolve the C++ standard header <cstdint> "
        "(the GCC installation selected by ccec has no libstdc++ headers)"
    )
    dirs = _query_gxx_include_dirs()
    if dirs:
        logging.warning("injected system C++ header search paths: %s", " ".join(dirs))
    else:
        logging.error("failed to obtain system C++ header search paths; set CPLUS_INCLUDE_PATH and retry")
    return dirs


def get_common_options(args):
    tikcpp_path = os.path.join(args.code_root, "3rdparty", "compiler", "tikcpp")
    options = ['-x', 'cce']
    options.append("-I.")
    options.append("-I" + tikcpp_path)
    options.append("-I" + os.path.join(tikcpp_path, "tikcfw"))
    options.append("-I" + os.path.join(tikcpp_path, "tikcfw", "impl"))
    options.append("-I" + os.path.join(tikcpp_path, "tikcfw", "interface"))
    if args.include_directories:
        for include_dir in args.include_directories:
            options.append("-I" + include_dir)
    for std_include in args.cxx_std_includes:
        options.append("-isystem" + std_include)
    catlass_arch = get_catlass_arch(args.soc)
    if catlass_arch is not None:
        options.append(f"-DCATLASS_ARCH={catlass_arch}")
    if args.no_warning:
        options.append("-Wno-deprecated-declarations")
        options.append("-Wno-array-bounds")
        options.append("-Wno-macro-redefined")
    return options


def get_tiling_key_ids(src_file):
    with open(src_file, encoding="utf-8") as f:
        s = f.read()
        patt = r"TILING_KEY_IS\((\d+)\)"
        pattern = re.compile(patt)
        tiling_key_list = list(dict.fromkeys(pattern.findall(s)))
        if tiling_key_list:
            return tiling_key_list
        else:
            return [0]


def get_arch(soc, channel):
    arch_dict = {
        "ascend310b": {"vector": "dav-m300", "cube": "dav-m300"},
        "ascend310p": {"vector": "dav-m200", "cube": "dav-m200"},
        "ascend910": {"vector": "dav-c100", "cube": "dav-c100"},
        "ascend910b": {"vector": "dav-c220-vec", "cube": "dav-c220-cube", "mix": "mix"},
        "ascend950": {"vector": "dav-c310", "cube": "dav-c310", "mix": "mix"},
    }
    try:
        return arch_dict[soc][channel]
    except KeyError:
        logging.error("input soc %s or channel %s is invalid", soc, channel)
        return "None"


def exe_cmd(cmd):
    # cmd 必须是参数列表, 禁止拼接为字符串后交给 shell 执行, 避免命令注入
    logging.debug("command: %s", cmd)
    try:
        result = subprocess.run(cmd, check=False, shell=False)  # nosec B603
    except OSError as e:
        logging.error("execute command failed, command: %s, error: %s", cmd, e)
        return -1
    if result.returncode != 0:
        logging.error("execute command failed, command: %s", cmd)
        return -1
    return 0


def _compile_one_tiling_key(args, key, arch, options, mssanitizer_path):
    """Compile a single tiling key and return (key_index, dsts_list, success)."""
    key_dsts = []
    if args.soc in ("ascend310p", "ascend910"):
        dst = os.path.splitext(args.dst)[0] + f"_{key}.o"
        opt = options + [f'-D{args.kernel}={args.kernel}_{key}', f'-DTILING_KEY_VAR={key}']
        compile_cmd = gen_compile_cmd(args, dst, arch, opt)
        if exe_cmd(compile_cmd) != 0:
            return (key, key_dsts, False)
        key_dsts.append(dst)
        if args.use_mssanitizer == "ON" and args.soc == "ascend310p":
            key_dsts.append("--dependent-libraries")
            key_dsts.append(os.path.join(mssanitizer_path, "libsanitizer_stub_dav-m200.a"))
    elif args.soc == "ascend910b":
        if args.channel != "mix":
            dst = os.path.splitext(args.dst)[0] + f"_{key}.o"
            opt = options + [f'-D{args.kernel}={args.kernel}_{key}', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_v220(args, dst, arch, opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
            if args.use_mssanitizer == "ON":
                key_dsts.append("--dependent-libraries")
                key_dsts.append(os.path.join(mssanitizer_path, "libsanitizer_stub_dav-c220-cube.a"))
                key_dsts.append(os.path.join(mssanitizer_path, "libsanitizer_stub_dav-c220-vec.a"))
        else:
            dst = os.path.splitext(args.dst)[0] + f"_mix_aic_{key}.o"
            aic_opt = options + [f'-D{args.kernel}={args.kernel}_{key}_mix_aic', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_v220(args, dst, "dav-c220-cube", aic_opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
            if args.use_mssanitizer == "ON":
                key_dsts.append("--dependent-libraries")
                key_dsts.append(os.path.join(mssanitizer_path, "libsanitizer_stub_dav-c220-cube.a"))
            dst = os.path.splitext(args.dst)[0] + f"_mix_aiv_{key}.o"
            aiv_opt = options + [f'-D{args.kernel}={args.kernel}_{key}_mix_aiv', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_v220(args, dst, "dav-c220-vec", aiv_opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
            if args.use_mssanitizer == "ON":
                key_dsts.append("--dependent-libraries")
                key_dsts.append(os.path.join(mssanitizer_path, "libsanitizer_stub_dav-c220-vec.a"))
    elif args.soc == "ascend310b":
        dst = os.path.splitext(args.dst)[0] + f"_{key}.o"
        opt = options + [f'-D{args.kernel}={args.kernel}_{key}', f'-DTILING_KEY_VAR={key}']
        compile_cmd = gen_compile_cmd_v300(args, dst, arch, opt)
        if exe_cmd(compile_cmd) != 0:
            return (key, key_dsts, False)
        key_dsts.append(dst)
    elif args.soc == "ascend950":
        if args.channel != "mix":
            dst = os.path.splitext(args.dst)[0] + f"_{key}.o"
            opt = options + [f'-D{args.kernel}={args.kernel}_{key}', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_c310(args, dst, arch, opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
        else:
            dst = os.path.splitext(args.dst)[0] + f"_mix_aic_{key}.o"
            aic_opt = options + [f'-D{args.kernel}={args.kernel}_{key}_mix_aic', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_c310(args, dst, "dav-c310", aic_opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
            dst = os.path.splitext(args.dst)[0] + f"_mix_aiv_{key}.o"
            aiv_opt = options + [f'-D{args.kernel}={args.kernel}_{key}_mix_aiv', f'-DTILING_KEY_VAR={key}']
            compile_cmd = gen_compile_cmd_c310(args, dst, "dav-c310", aiv_opt)
            if exe_cmd(compile_cmd) != 0:
                return (key, key_dsts, False)
            key_dsts.append(dst)
    return (key, key_dsts, True)


def compile_ascendc_operation(args):
    dsts = []
    kernels = []
    ccec = os.path.join(args.code_root, '3rdparty', 'compiler', 'ccec_compiler', 'bin', 'ccec')
    args.cxx_std_includes = _needs_cxx_std_include(ccec, args.code_root)
    options = get_common_options(args)
    arch = get_arch(args.soc, args.channel)
    ascend_home_path = os.getenv("ASCEND_HOME_PATH", "ASCEND_HOME_PATH does not exist.")
    mssanitizer_path = os.path.join(ascend_home_path, "tools", "mssanitizer", "lib64")

    if arch == "None":
        return -1
    tiling_key_ids = get_tiling_key_ids(args.srcs)
    logging.debug("tiling_key_ids: %s", tiling_key_ids)
    # Compile all tiling keys in parallel using ThreadPoolExecutor
    max_workers = min(8, len(tiling_key_ids)) if len(tiling_key_ids) > 1 else 1
    results = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=max_workers) as executor:
        futures = {}
        for key in tiling_key_ids:
            future = executor.submit(_compile_one_tiling_key, args, key, arch, options, mssanitizer_path)
            futures[future] = key
        for future in concurrent.futures.as_completed(futures):
            key, key_dsts, success = future.result()
            if not success:
                return -1
            results[key] = key_dsts

    # Collect results in original tiling key order
    for key in tiling_key_ids:
        dsts.extend(results[key])
        kernels.append(f'{args.kernel}_{key}')

    if exe_cmd(gen_fatbin_cmd(args, dsts, args.dst)) != 0:
        return -1
    gen_json(args, kernels)
    return 0


if __name__ == '__main__':
    input_args = parse_args()
    if not check_kernel_name(input_args.kernel):
        sys.exit(1)
    output_dir = os.path.dirname(input_args.dst)
    if output_dir:
        os.makedirs(output_dir, exist_ok=True)
    res = compile_ascendc_operation(input_args)
    if res != 0:
        logging.error("compile ascend C failed!")
        sys.exit(1)
