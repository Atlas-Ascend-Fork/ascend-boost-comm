# Ascend Boost Comm 库开发单算子示例
本教程以add算子为例，提供能够基于Ascend Boost Comm运行的算子编写教程.

### 算子功能
两个输入张量的对应元素相加，得到一个输出张量：`z[i] = x[i] + y[i]`。
本教程测试使用相同形状的FP16一维张量。`OpParam::Addcustom` 不包含维度参数，
测试中的算子参数应为空字典 `{}`。
![AddcustomOperation](zh/images/addcustom_operation.png)
### 新增文件
- 在`example/ops`下新增`addcustom`目录，该目录下主要存放算子实现部分的代码，文件具体内容见后文，目录结构如下：
    ```
    addcustom
    ├── op_kernel			        // device侧实现文件(包括核函数入口、以及实现文件)
    │   └── addcustom.cpp
    ├── tiling			            // 新增算子tiling
    │   ├── addcustom_tiling.cpp	// tiling实现核心算法
    │   ├── addcustom_tiling.h		// 算子tiling接口
    │   └── tiling_data.h			// tiling和kernel传递结构体tiling_data的定义
    ├── CMakeLists.txt			    // 新增算子编译CMake
    ├── addcustom_kernel.cpp		// 校验
    └── addcustom_operation.cpp		// shape验证
    ```

- 新增`example/include/atbops/params/addcustom.h`文件定义 `Addcustom` 操作的参数结构体，内容如下：
    ```c++
    #ifndef ATBOPS_PARAMS_ADDCUSTOM_H
    #define ATBOPS_PARAMS_ADDCUSTOM_H

    #include <cstdint>
    #include <string>
    #include <sstream>
    #include <mki/utils/SVector/SVector.h>

    namespace Mki {
    namespace OpParam {
    struct Addcustom {

        bool operator==(const Addcustom &other) const
        {
            (void)other;
            return true;
        }
    };

    } // namespace OpParam
    } // namespace Mki

    #endif
    ```

### 修改文件
- 在`example/include/atbops/params/params.h`中包含新增的头文件`example/include/atbops/params/addcustom.h`:
    ```c++
    #include "atbops/params/addcustom.h"
    ```
## 环境准备

您可参考[环境准备](../README.md#环境构建)进行编译和测试环境搭建，环境准备好之后，就可以开始算子开发之旅。
## 算子实现
算子实现主要包括：device侧算子实现和host侧tiling实现。
### tiling开发
tiling开发的核心概念：`TilingData`、`Workspace`、`TilingKey`、`BlockDim`等，可访问[术语表-昇腾社区](https://www.hiascend.com/document/detail/zh/canncommercial/82RC1/opdevg/Ascendcopdevg/atlas_ascendc_10_00013.html)查看。

#### tiling_data.h

文件路径：`example/ops/addcustom/tiling/tiling_data.h`
主要功能：描述执行tiling计算所需的结构化数据定义。

```c++
#ifndef ATBOPS_ADDCUSTOM_TILING_DATA
#define ATBOPS_ADDCUSTOM_TILING_DATA

#include <cstdint>

namespace Mki {
// 每个核至少处理的元素数。half 按 32 字节对齐时为 16 个元素，这里取更大的切分粒度。
constexpr uint32_t ADDCUSTOM_MIN_BLOCK_LENGTH = 32;
// DataCopy 搬运 half 时，元素个数需要 32 字节对齐。
constexpr uint32_t ADDCUSTOM_ELEM_ALIGN = 16;
// 核间切分按 64B cache line 对齐（32 个 half），保证不同核不会写同一条 cache line。
constexpr uint32_t ADDCUSTOM_BLOCK_ALIGN = 32;
// 三块 half UB（x/y/z）共用约 96KB，单 tile 取 16384 个元素并保持对齐。
constexpr uint32_t ADDCUSTOM_MAX_TILE_LENGTH = 16384;

struct AddcustomTilingData {
    uint32_t totalLength;   // 总数据长度
    uint32_t formerNum;     // 前 formerNum 个核对齐切分核数（blockDim>1 时为 blockDim-1）
    uint32_t formerLength;  // 前 formerNum 个核各自的元素个数，为 ADDCUSTOM_BLOCK_ALIGN 的倍数
    uint32_t tailLength;    // 最后一个核的元素个数，承接剩余尾部
};

// 单个核负责的区间范围。
struct AddcustomBlockRange {
    uint32_t start;
    uint32_t length;
};

// 单核内的分块计划：alignLength 走 DataCopy，剩余尾元素走 UB 尾块搬运。
struct AddcustomTilePlan {
    uint32_t tileLength;
    uint32_t alignLength;
};

// host 侧与 kernel 侧共用同一套实现，需同时支持两种编译环境。
#if defined(__CCE_AICORE__) || defined(__CCE_KT_TEST__)
#define ADDCUSTOM_FN __aicore__ inline
#else
#define ADDCUSTOM_FN inline
#endif

// 前 formerNum 个核各处理 formerLength 个元素（起点与长度均按 64B 对齐），其余核处理
// tailLength 个元素。
ADDCUSTOM_FN AddcustomBlockRange GetAddcustomBlockRange(const AddcustomTilingData &tiling, uint32_t blockIdx)
{
    AddcustomBlockRange range{0, 0};
    if (blockIdx < tiling.formerNum) {
        range.length = tiling.formerLength;
        range.start = static_cast<uint32_t>(static_cast<uint64_t>(blockIdx) * tiling.formerLength);
    } else {
        range.length = tiling.tailLength;
        uint64_t start = static_cast<uint64_t>(tiling.formerNum) * tiling.formerLength +
                         static_cast<uint64_t>(blockIdx - tiling.formerNum) * tiling.tailLength;
        range.start = static_cast<uint32_t>(start);
    }
    return range;
}

// 对齐部分走向量 DataCopy；不足对齐的尾元素由 kernel 经 UB 尾块搬运（910B 用
// DataCopyPad），不与对齐段共用同一 cache line 标量写回。
ADDCUSTOM_FN AddcustomTilePlan MakeAddcustomTilePlan(uint32_t blockLength)
{
    AddcustomTilePlan plan{0, 0};
    plan.alignLength = blockLength / ADDCUSTOM_ELEM_ALIGN * ADDCUSTOM_ELEM_ALIGN;
    if (plan.alignLength == 0) {
        return plan;
    }
    plan.tileLength = plan.alignLength < ADDCUSTOM_MAX_TILE_LENGTH ? plan.alignLength : ADDCUSTOM_MAX_TILE_LENGTH;
    return plan;
}

#undef ADDCUSTOM_FN
}  // namespace Mki
#endif
```

#### addcustom_tiling.h
文件路径：`example/ops/addcustom/tiling/addcustom_tiling.h`
主要功能：tiling过程主要是完成数据的切分，这里则是函数声明。
```c++
#ifndef ATBOPS_ADDCUSTOM_TILING_H
#define ATBOPS_ADDCUSTOM_TILING_H

#include <mki/kernel_info.h>
#include <mki/launch_param.h>
#include <mki/utils/status/status.h>

#include <cstdint>

#include "tiling_data.h"

namespace Mki {
// 按总长度与 vector 核数计算各核切分，host 与 kernel 共用同一套偏移计算。
Status BuildAddcustomTiling(uint32_t totalLength, uint32_t coreNum, AddcustomTilingData &tilingData,
                            uint32_t &blockDim);
Status AddcustomTiling(const LaunchParam &launchParam, KernelInfo &kernelInfo);
}  // namespace Mki

#endif  // ATBOPS_ADDCUSTOM_TILING_H
```

#### addcustom_tiling.cpp
文件路径：`example/ops/addcustom/tiling/addcustom_tiling.cpp`
主要功能：实现切分功能的主体函数(具体函数实现请参考上面文件路径下的内容)
```c++
#include "addcustom_tiling.h"

#include <mki/utils/assert/assert.h>
#include <mki/utils/log/log.h>
#include <mki/utils/platform/platform_info.h>

#include <algorithm>
#include <cstdint>
#include <limits>

#include "atbops/params/addcustom.h"
#include "tiling_data.h"

// 切分相关常量（ADDCUSTOM_MIN_BLOCK_LENGTH、ADDCUSTOM_ELEM_ALIGN、
// ADDCUSTOM_BLOCK_ALIGN、ADDCUSTOM_MAX_TILE_LENGTH）定义在 tiling_data.h 中。

namespace Mki {
// 按总长度与 vector 核数计算各核切分，host 与 kernel 共用同一套偏移计算。
Status BuildAddcustomTiling(uint32_t totalLength, uint32_t coreNum, AddcustomTilingData &tilingData,
                            uint32_t &blockDim)
{
    // 具体函数实现请参考上面文件路径下的内容
}

Status AddcustomTiling(const LaunchParam &launchParam, KernelInfo &kernelInfo)
{
    // 具体函数实现请参考上面文件路径下的内容
}
} // namespace Mki
```

### kernel开发
kernel相关的`Compute`、`CopyIn`、`CopyOut`等概念，可访问[术语表-昇腾社区](https://www.hiascend.com/document/detail/zh/canncommercial/82RC1/opdevg/Ascendcopdevg/atlas_ascendc_10_00013.html)查看。
#### addcustom.cpp
文件路径：`example/ops/addcustom/op_kernel/addcustom.cpp`
主要功能：根据tiling信息完成所有数据的搬运和计算。
```c++
#include "kernel_operator.h"
#include "ops/utils/common/kernel/kernel_utils.h"
#include "ops/addcustom/tiling/tiling_data.h"

static constexpr uint32_t BUFFER_NUM = 1;

class Addcustom {
public:
    __aicore__ inline Addcustom() {}
    __aicore__ inline void Init(GM_ADDR x, GM_ADDR y, GM_ADDR z, const Mki::AddcustomTilingData &tiling)
    {
        // 按 block 起始和实际长度处理，尾块元素单独补齐。具体实现请参考上面文件路径下的内容
    }
    __aicore__ inline void Process()
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

private:
    // 对齐段：GM -> UB -> 向量 Add -> GM，长度均按 ADDCUSTOM_ELEM_ALIGN 对齐。
    __aicore__ inline void ProcessVector()
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
    // Ascend910B：尾块经 UB + DataCopyPad 搬运，避免与对齐段共用同一 cache line。
    __aicore__ inline void ProcessTailPad()
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
    // Ascend910 不支持 DataCopyPad，存在非对齐尾元素时整段走标量计算。
    __aicore__ inline void ProcessScalar(uint32_t offset, uint32_t len)
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
    __aicore__ inline void CopyIn(uint32_t offset, uint32_t len)
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
    __aicore__ inline void Compute(uint32_t len)
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
    __aicore__ inline void CopyOut(uint32_t offset, uint32_t len)
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

private:
    AscendC::TPipe pipe;
    AscendC::TQue<AscendC::QuePosition::VECIN, BUFFER_NUM> inQueueX, inQueueY;
    AscendC::TQue<AscendC::QuePosition::VECOUT, BUFFER_NUM> outQueueZ;
    AscendC::GlobalTensor<half> xGm;
    AscendC::GlobalTensor<half> yGm;
    AscendC::GlobalTensor<half> zGm;
    uint32_t blockLength{0};
    uint32_t alignLength{0};
    uint32_t tileLength{0};
};

inline __aicore__ void InitTilingData(const __gm__ uint8_t *p_tilingdata, Mki::AddcustomTilingData *tilingdata)
{
    // 具体函数实现请参考上面文件路径下的内容
}

extern "C" __global__ __aicore__ void addcustom(GM_ADDR x, GM_ADDR y, GM_ADDR z, GM_ADDR tiling)
{
    // 具体函数实现请参考上面文件路径下的内容
}
```

#### addcustom_kernel.cpp
文件路径：`example/ops/addcustom/addcustom_kernel.cpp`
主要功能：启动device侧实现前，对输入和输出进行了检查，以及进行device侧的初始化。
```c++
#include <mki/base/kernel_base.h>
#include <mki_loader/op_register.h>
#include <mki/utils/assert/assert.h>
#include <mki/utils/log/log.h>
#include "atbops/params/params.h"
#include "ops/addcustom/tiling/addcustom_tiling.h"
#include "ops/addcustom/tiling/tiling_data.h"

namespace Mki {

class AddcustomKernel : public KernelBase {
public:
    explicit AddcustomKernel(const std::string &kernelName, const BinHandle *handle) noexcept
        : KernelBase(kernelName, handle)
    {
    }

    /* --------- 框架回调 --------- */
    bool CanSupport(const LaunchParam &launchParam) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

    uint64_t GetTilingSize(const LaunchParam &launchParam) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

    Status InitImpl(const LaunchParam &launchParam) override
    {
       // 具体函数实现请参考上面文件路径下的内容
    }
};

/* ---------- 注册到框架 ---------- */
REG_KERNEL_BASE(AddcustomKernel);

}   // namespace Mki
```
#### addcustom_operation.cpp

文件路径：`example/ops/addcustom/addcustom_operation.cpp`
主要功能：定义 Operation 行为（Operation 是 Ascend Boost Comm 框架下 op 的最高程度抽象），包括选择最佳 kernel 的策略。

```c++
#include <mki/base/operation_base.h>
#include <mki_loader/op_register.h>
#include <mki/utils/log/log.h>
#include "atbops/params/params.h"

namespace Mki {
using namespace Mki;

static constexpr int32_t INPUT_NUM  = 2;
static constexpr int32_t OUTPUT_NUM = 1;

class AddcustomOperation : public OperationBase {
public:
    explicit AddcustomOperation(const std::string &opName) noexcept : OperationBase(opName) {}

    /* ---------- 选择最佳kernel策略 ---------- */
    Kernel *GetBestKernel(const LaunchParam &launchParam) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

    /* ---------- 张量数量 ---------- */
    int64_t GetInputNum(const Any &specificParam) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

    int64_t GetOutputNum(const Any &specificParam) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }

protected:
    /* ---------- 形状推导 ---------- */
    Status InferShapeImpl(const LaunchParam &launchParam,
                          SVector<Tensor> &outTensors) const override
    {
        // 具体函数实现请参考上面文件路径下的内容
    }
};

/* ---------- 注册 ---------- */
REG_OPERATION(AddcustomOperation);

}  // namespace Mki
```

## 构建与测试

### CMakeLists.txt
文件路径：`example/ops/addcustom/CMakeLists.txt`
主要功能：文件编译。
```
set(addcustom_srcs
    ${CMAKE_CURRENT_LIST_DIR}/addcustom_operation.cpp
    ${CMAKE_CURRENT_LIST_DIR}/addcustom_kernel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/tiling/addcustom_tiling.cpp
)

add_operation(AddcustomOperation "${addcustom_srcs}")

add_kernel(addcustom ascend910 vector
    op_kernel/addcustom.cpp
    AddcustomKernel)

add_kernel(addcustom ascend910b vector
    op_kernel/addcustom.cpp
    AddcustomKernel)
```

### 算子编译与环境变量设置
Ascend Boost Comm仓的构建脚本文件为`scripts/build.sh`，初次执行算子测试需要先编译测试框架testframework。若本机 **GCC ≥ 12**，请在命令后追加 `--no_werror`（详见 [README 编译说明](../README.md#编译说明)）：
```shell
bash scripts/build.sh testframework
```

如果此前编译过示例，本次又新增或重命名了算子或 kernel，请先将已有的 `configs/op_list.yaml` 移到备份位置。示例构建只在该文件不存在时扫描源码并生成清单。若手动调整过清单，可对照备份将所需设置应用到新清单后再编译。

随后编译 `example` 中的算子：
```shell
bash scripts/build.sh example
```
编译后需要设置环境变量：

```shell
source output/mki/set_env.sh
```

### 调试日志

算子代码中可用 `MKI_LOG(INFO) << "..."` 输出调试信息，写法可参考 `example/ops/addcustom/tiling/addcustom_tiling.cpp`。

**注意**：MKI 日志默认只输出 ERROR 及以上级别，且默认不打印到终端。因此按上文步骤直接运行示例时，新增的 `MKI_LOG(INFO)` 不会产生任何可见输出，并非代码未执行。

相关环境变量说明如下：

| 环境变量 | 取值 | 说明 |
|---|---|---|
| `ASCEND_GLOBAL_LOG_LEVEL` | `0`=TRACE（含 DEBUG）、`1`=INFO、`2`=WARN、`3`=ERROR（默认）、`4`=关闭日志 | 全局日志级别，只输出不低于该级别的日志 |
| `ASCEND_SLOG_PRINT_TO_STDOUT` | `1` | 将日志输出到终端；不设置时只写入日志文件 |
| `ASCEND_MODULE_LOG_LEVEL` | 例如 `OP=1` | 覆盖全局级别的开关，设置后优先于 `ASCEND_GLOBAL_LOG_LEVEL`；键名须为 `OP`，其他键名不生效。注意其作用范围为整个进程，并非仅限 OP 模块内的日志 |

使 INFO 级别日志输出到终端：

```shell
export ASCEND_GLOBAL_LOG_LEVEL=1
export ASCEND_SLOG_PRINT_TO_STDOUT=1
python example/tests/pythontest/optest/test_addcustom.py
```

若仅设置 `ASCEND_GLOBAL_LOG_LEVEL=1` 而未设置 `ASCEND_SLOG_PRINT_TO_STDOUT`，日志不会出现在终端，而是写入日志文件。

日志目录按以下优先级确定：

| 环境变量（优先级从高到低） | 日志目录 |
|---|---|
| `ASCEND_PROCESS_LOG_PATH` | `$ASCEND_PROCESS_LOG_PATH/atb/` |
| `ASCEND_WORK_PATH` | `$ASCEND_WORK_PATH/log/atb/` |
| 均未设置 | `$HOME/ascend/log/atb/` |

日志文件名格式为 `atb_<进程号>_<日期时间>.log`，例如 `$HOME/ascend/log/atb/atb_12345_20261113170000.log`。

> **排查提示**：若已设置日志级别仍看不到文件日志，请检查日志目录所在文件系统的剩余空间。打开日志文件时，剩余空间不超过 10 GiB（10,737,418,240 字节）会跳过本次文件日志写入。另外，若代码中只有低于当前级别的日志（例如默认级别下仅有一条 `MKI_LOG(INFO)`），则不会产生任何日志文件。

### 测试
为了对所编写的算子进行测试，可在`example/tests/pythontest/optest/`目录下新增test_addcustom.py：
```python
import os
import unittest
import numpy as np
import torch
import sys
import logging

sys.path.append(f"{os.environ['MKI_HOME_PATH']}/tests/pythontest")
import op_test


OP_NAME = "AddcustomOperation"
OP_PARAM0 = {}


class TestAddcustom(op_test.OpTest):
    def golden_calc(self, in_tensors):
        a = in_tensors[0]
        b = in_tensors[1]
        return [a + b]

    def golden_compare(self, out_tensors, golden_out_tensors):

        return torch.allclose(out_tensors[0], golden_out_tensors[0], rtol=0.001, atol=0.001)

    def test_2d_half(self):
        shape = (2 * 16,)
        a = torch.randn(shape).to(torch.float16)
        b = torch.randn(shape).to(torch.float16)

        self.set_param(OP_NAME, OP_PARAM0)
        self.execute([a, b], [torch.ones(shape).to(torch.float16)])


if __name__ == '__main__':
    unittest.main()

```
通过以下命令执行测试脚本：
```shell
python example/tests/pythontest/optest/test_addcustom.py
```
