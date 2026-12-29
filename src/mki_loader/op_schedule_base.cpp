/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "mki_loader/op_schedule_base.h"

#include <fstream>
#include <mutex>
#include <shared_mutex>

#include "loader.h"
#include "mki/base/kernel_base.h"
#include "mki/utils/assert/assert.h"
#include "mki/utils/log/log.h"

namespace Mki
{
namespace
{
// Registered operations are shared across schedules. Keep the lock out of the public class layout.
std::shared_mutex &ScheduleMutex()
{
    static std::shared_mutex mutex;
    return mutex;
}
}  // namespace

OpScheduleBase::OpScheduleBase()
{
    uint32_t i = kernelMap_.size();
    MKI_LOG(INFO) << "operation count:" << i;
}

OpScheduleBase::~OpScheduleBase() {}

std::vector<Operation *> OpScheduleBase::GetAllOperations() const
{
    std::shared_lock<std::shared_mutex> lock(ScheduleMutex());
    std::vector<Operation *> ops;
    for (const auto &it : opMap_)
    {
        if (it.second != nullptr)
        {
            ops.push_back(it.second);
        }
    }
    return ops;
}

Operation *OpScheduleBase::GetOperationByName(const std::string &opName) const
{
    std::shared_lock<std::shared_mutex> lock(ScheduleMutex());
    auto it = opMap_.find(opName);
    return it == opMap_.end() ? nullptr : it->second;
}

Kernel *OpScheduleBase::GetKernelInstance(const std::string &kernelName) const
{
    Kernel const *kernel = nullptr;
    {
        std::shared_lock<std::shared_mutex> lock(ScheduleMutex());
        auto it = kernelMap_.find(kernelName);
        if (it != kernelMap_.end())
        {
            kernel = it->second;
        }
    }
    return kernel == nullptr ? nullptr : kernel->Clone();
}

void OpScheduleBase::AddAllOperations(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                                      const AicpuKernelCreators &aicpuKerCreators, const BinaryBasicInfoMap &binMap)
{
    std::unique_lock<std::shared_mutex> lock(ScheduleMutex());
    AddAllOperationsLocked(opCreators, kerCreators, aicpuKerCreators, binMap);
}

void OpScheduleBase::AddAllOperationsLocked(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                                            const AicpuKernelCreators &aicpuKerCreators,
                                            const BinaryBasicInfoMap &binMap)
{
    if (loader_ && loader_->IsValid())
    {
        return;
    }

    loader_ = std::make_unique<Loader>(opCreators, kerCreators, aicpuKerCreators, binMap);
    if (!loader_->IsValid())
    {
        return;
    }
    auto &ops = loader_->GetAllOperations();
    MKI_LOG(INFO) << "operation count:" << ops.size();
    for (const auto &[opName, op] : ops)
    {
        MKI_LOG(DEBUG) << "add op name:" << opName;
        AddOperationByName(op);
        AddOperationKernels(op);
    }
}

void OpScheduleBase::UpdateLoaderBinary(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                                        const AicpuKernelCreators &aicpuKerCreators, const BinaryBasicInfoMap &binMap)
{
    std::unique_lock<std::shared_mutex> lock(ScheduleMutex());
    if (loader_ == nullptr)
    {
        AddAllOperationsLocked(opCreators, kerCreators, aicpuKerCreators, binMap);
        return;
    }
    loader_->ReLoad();
    if (!loader_->IsValid())
    {
        MKI_LOG(ERROR) << "loader reload failed";
        return;
    }
    for (const auto &[opName, op] : loader_->GetAllOperations())
    {
        if (op == nullptr)
        {
            continue;
        }
        opMap_[opName] = op;
        for (const auto &kernel : op->GetKernelList())
        {
            if (kernel != nullptr && kernelMap_.find(kernel->GetName()) == kernelMap_.end())
            {
                AddKernel(kernel);
            }
        }
    }
}

void OpScheduleBase::AddOperationByName(Operation *op)
{
    MKI_CHECK(op != nullptr, "op is nullptr", return);
    std::string opName = op->GetName();
    auto it = opMap_.find(opName);
    if (it == opMap_.end())
    {
        opMap_.insert(std::make_pair(opName, op));
    }
    else
    {
        MKI_LOG(WARN) << "opName:" << opName << " repeat";
    }
}

void OpScheduleBase::AddOperationKernels(const Operation *op)
{
    MKI_CHECK(op != nullptr, "op is nullptr", return);
    KernelList kernelList = op->GetKernelList();
    for (const auto &kernel : kernelList)
    {
        if (kernel == nullptr)
        {
            continue;
        }
        AddKernel(kernel);
    }
}

void OpScheduleBase::AddKernel(Kernel const *kernel)
{
    MKI_CHECK(kernel != nullptr, "kernel is nullptr", return);
    std::string kernelName = kernel->GetName();
    auto it = kernelMap_.find(kernelName);
    if (it == kernelMap_.end())
    {
        kernelMap_.insert(std::make_pair(kernelName, kernel));
    }
    else
    {
        MKI_LOG(WARN) << "kernelName:" << kernelName << " repeat";
    }
}

void OpScheduleBase::UpdateLoader() {}

}  // namespace Mki
