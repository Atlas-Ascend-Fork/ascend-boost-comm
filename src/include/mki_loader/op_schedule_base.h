/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef MKI_LOADER_OP_SCHEDULE_H
#define MKI_LOADER_OP_SCHEDULE_H
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "mki/operation.h"
#include "mki/run_info.h"
#include "mki_loader/creator.h"

namespace Mki
{
class Loader;
class OpScheduleBase
{
   public:
    OpScheduleBase(const OpScheduleBase &) = delete;
    OpScheduleBase &operator=(const OpScheduleBase &) = delete;
    OpScheduleBase();
    virtual ~OpScheduleBase();
    std::vector<Operation *> GetAllOperations() const;
    Operation *GetOperationByName(const std::string &opName) const;
    Kernel *GetKernelInstance(const std::string &kernelName) const;
    virtual void UpdateLoader();

   protected:
    void AddAllOperations(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                          const AicpuKernelCreators &aicpuKerCreators, const BinaryBasicInfoMap &binMap);
    // Serialized with query methods by the schedule lock; callers traversing Operation::GetKernelList() on returned
    // pointers must still serialize with UpdateLoaderBinary().
    void UpdateLoaderBinary(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                            const AicpuKernelCreators &aicpuKerCreators, const BinaryBasicInfoMap &binMap);

   private:
    void AddAllOperationsLocked(const OperationCreators &opCreators, const KernelCreators &kerCreators,
                                const AicpuKernelCreators &aicpuKerCreators, const BinaryBasicInfoMap &binMap);
    void AddOperationByName(Operation *op);
    void AddOperationKernels(const Operation *op);
    void AddKernel(Kernel const *kernel);

   private:
    std::unique_ptr<Loader> loader_;
    std::unordered_map<std::string, Mki::Operation *> opMap_;
    KernelMap kernelMap_;
};
}  // namespace Mki

#endif
