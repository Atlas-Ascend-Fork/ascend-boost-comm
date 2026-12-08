/*
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <mki/base/operation_base.h>
#include <mki/utils/checktensor/check_tensor.h>
#include <mki/utils/log/log.h>
#include <mki_loader/op_register.h>

#include "atbops/params/params.h"

namespace Mki
{
using namespace Mki;

static constexpr int32_t INPUT_NUM = 2;
static constexpr int32_t OUTPUT_NUM = 1;

class AddcustomOperation : public OperationBase
{
   public:
    explicit AddcustomOperation(const std::string &opName) noexcept : OperationBase(opName) {}

    /* ---------- 选择内核 ---------- */
    Kernel *GetBestKernel(const LaunchParam &launchParam) const override
    {
        MKI_CHECK(IsConsistent(launchParam), "Fail to check consistent", return nullptr);

        MKI_CHECK(launchParam.GetParam().Type() == typeid(OpParam::Addcustom), "OpParam invalid", return nullptr);

        auto dtype = launchParam.GetInTensor(0).desc.dtype;
        MKI_CHECK(dtype == TENSOR_DTYPE_FLOAT16, "Only Float16 supported", return nullptr);
        MKI_CHECK(launchParam.GetInTensor(1).desc.dtype == dtype, "1st and 2nd inTensor's dtype must be same",
                  return nullptr);

        return GetKernelByName("AddcustomKernel");  // 内核名字必须与注册一致
    }

    /* ---------- 张量数量 ---------- */
    int64_t GetInputNum(const Any &specificParam) const override
    {
        (void)specificParam;
        return INPUT_NUM;
    }

    int64_t GetOutputNum(const Any &specificParam) const override
    {
        (void)specificParam;
        return OUTPUT_NUM;
    }

   protected:
    /* ---------- 形状推导 ---------- */
    Status InferShapeImpl(const LaunchParam &launchParam, SVector<Tensor> &outTensors) const override
    {
        MKI_CHECK(CheckAddcustom(launchParam), "Failed to check addcustom launch param",
                  return Status::FailStatus(ERROR_INFERSHAPE_ERROR, "Failed to check addcustom launch param"));

        /* 输出形状 = 输入形状 */
        outTensors[0].desc = launchParam.GetInTensor(0).desc;
        return Status::OkStatus();
    }

   private:
    /* ---------- 综合校验：param 类型 + 输入数量 + 输入张量 ---------- */
    bool CheckAddcustom(const LaunchParam &launchParam) const
    {
        MKI_CHECK(launchParam.GetParam().Type() == typeid(OpParam::Addcustom), "OpParam is invalid", return false);

        MKI_CHECK(launchParam.GetInTensorCount() == static_cast<size_t>(INPUT_NUM), "addcustom input num is invalid",
                  return false);

        return CheckInputTensors(launchParam);
    }

    /* ---------- 输入张量校验 ----------
     * x/y 为逐元素相加的两输入：kernel 按第一输入的长度同时访问两输入，
     * 若 y 比 x 小（形状不一致）或 dtype 不同，会越界读 y 的内存，必须拒绝。 */
    bool CheckInputTensors(const LaunchParam &launchParam) const
    {
        auto &xTensor = launchParam.GetInTensor(0);
        auto &yTensor = launchParam.GetInTensor(1);

        MKI_CHECK(!CheckEmptyTensor(xTensor), "1st inTensor should not be null tensor", return false);
        MKI_CHECK(!CheckEmptyTensor(yTensor), "2nd inTensor should not be null tensor", return false);

        MKI_CHECK(xTensor.desc.dims.size() >= 1, "addcustom 1st input rank must be at least 1", return false);
        MKI_CHECK(yTensor.desc.dims.size() >= 1, "addcustom 2nd input rank must be at least 1", return false);

        auto dtype = xTensor.desc.dtype;
        MKI_CHECK(dtype == TENSOR_DTYPE_FLOAT16, "addcustom only support Float16", return false);
        MKI_CHECK(yTensor.desc.dtype == dtype, "addcustom 1st and 2nd inTensor's dtype must be same", return false);

        MKI_CHECK(xTensor.desc.dims == yTensor.desc.dims, "addcustom 1st and 2nd inTensor's shape must be same",
                  return false);

        return true;
    }
};

/* ---------- 注册 ---------- */
REG_OPERATION(AddcustomOperation);

}  // namespace Mki
