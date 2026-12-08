/*
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <mki/base/kernel_base.h>
#include <mki/utils/assert/assert.h>
#include <mki/utils/log/log.h>
#include <mki_loader/op_register.h>

#include "atbops/params/params.h"
#include "ops/addcustom/tiling/addcustom_tiling.h"
#include "ops/addcustom/tiling/tiling_data.h"

namespace Mki
{

// 算子固定输入/输出张量数量。
static constexpr uint32_t ADDCUSTOM_INPUT_NUM = 2;
static constexpr uint32_t ADDCUSTOM_OUTPUT_NUM = 1;

class AddcustomKernel : public KernelBase
{
   public:
    explicit AddcustomKernel(const std::string &kernelName, const BinHandle *handle) noexcept
        : KernelBase(kernelName, handle)
    {
    }

    /* --------- 框架回调 --------- */
    bool CanSupport(const LaunchParam &launchParam) const override
    {
        MKI_CHECK(launchParam.GetInTensorCount() == ADDCUSTOM_INPUT_NUM, "addcustom in tensor num invalid",
                  return false);
        MKI_CHECK(launchParam.GetOutTensorCount() == ADDCUSTOM_OUTPUT_NUM, "addcustom out tensor num invalid",
                  return false);
        MKI_CHECK(launchParam.GetParam().Type() == typeid(OpParam::Addcustom), "Addcustom valid: param type invalid",
                  return false);
        return true;
    }

    uint64_t GetTilingSize(const LaunchParam &launchParam) const override
    {
        (void)launchParam;
        return sizeof(AddcustomTilingData);
    }

    Status InitImpl(const LaunchParam &launchParam) override
    {
        return AddcustomTiling(launchParam, kernelInfo_);  // 复用 addcustom_tiling.cpp 中的 tiling 函数
    }
};

/* ---------- 注册到框架 ---------- */
REG_KERNEL_BASE(AddcustomKernel);

}  // namespace Mki
