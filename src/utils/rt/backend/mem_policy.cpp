/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "mem_policy.h"

#include <unordered_map>

#include "mki/utils/log/log.h"

namespace Mki
{
namespace
{
// Explicit mapping from every MkiRtMemType onto a real aclrtMemMallocPolicy enumerator.
// The enums must not be cast into each other: MKIRT_MEM_HBM (0x2) equals
// ACL_MEM_MALLOC_NORMAL_ONLY and MKIRT_MEM_DDR (0x4) equals ACL_MEM_MALLOC_HUGE_ONLY_P2P, so a
// numeric cast silently selects a different memory pool.
const std::unordered_map<MkiRtMemType, aclrtMemMallocPolicy> MEM_TYPE_POLICY_MAP = {
    // RT_MEMORY_DEFAULT: no memory-type flag, page policy "huge page first, then default page".
    {MKIRT_MEM_DEFAULT, ACL_MEM_MALLOC_HUGE_FIRST},
    // High-bandwidth memory. ACL has a dedicated flag for it.
    {MKIRT_MEM_HBM, ACL_MEM_TYPE_HIGH_BAND_WIDTH},
    // Low-bandwidth memory. ACL has a dedicated flag for it.
    {MKIRT_MEM_DDR, ACL_MEM_TYPE_LOW_BAND_WIDTH},
    // P2P kinds have no memory-type flag. With a default memory type the driver turns the P2P
    // page policy into P2P_HBM when the SoC mixes HBM and DDR, otherwise P2P_DDR.
    {MKIRT_MEM_P2P_HBM, ACL_MEM_MALLOC_HUGE_FIRST_P2P},
    {MKIRT_MEM_P2P_DDR, ACL_MEM_MALLOC_HUGE_FIRST_P2P},
    // No ACL counterpart: keep default device memory instead of failing.
    {MKIRT_MEM_RDMA_HBM, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_SPM, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_DDR_NC, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_TS_4G, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_TS, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_HOST, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_RESERVED, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_L1, ACL_MEM_MALLOC_HUGE_FIRST},
    {MKIRT_MEM_L2, ACL_MEM_MALLOC_HUGE_FIRST},
};
}  // namespace

int MkiRtMemTypeToAclPolicy(MkiRtMemType memType, aclrtMemMallocPolicy *policy)
{
    if (policy == nullptr)
    {
        MKI_LOG(ERROR) << "acl malloc policy output is nullptr, memType:" << memType;
        return MKIRT_ERROR_PARA_CHECK_FAIL;
    }

    const auto found = MEM_TYPE_POLICY_MAP.find(memType);
    if (found != MEM_TYPE_POLICY_MAP.end())
    {
        *policy = found->second;
        return MKIRT_SUCCESS;
    }

    // Anything outside the enumerated kinds is a caller error, never a silent fallback.
    MKI_LOG(ERROR) << "unsupported MkiRtMemType for aclrtMalloc, memType:" << memType;
    return MKIRT_ERROR_PARA_CHECK_FAIL;
}
}  // namespace Mki
