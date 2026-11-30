/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include <acl/acl.h>
#include <gtest/gtest.h>

#include <cstdint>

#include "mki/utils/rt/rt.h"
#include "utils/rt/backend/mem_policy.h"

namespace Mki
{
constexpr uint64_t kAllocSize = 2 * 1024 * 1024;

// MKIRT_MEM_HBM (0x2) and MKIRT_MEM_DDR (0x4) share numeric values with unrelated ACL policies.
static_assert(static_cast<unsigned>(MKIRT_MEM_HBM) == static_cast<unsigned>(ACL_MEM_MALLOC_NORMAL_ONLY),
              "HBM collides with ACL_MEM_MALLOC_NORMAL_ONLY");
static_assert(static_cast<unsigned>(MKIRT_MEM_DDR) == static_cast<unsigned>(ACL_MEM_MALLOC_HUGE_ONLY_P2P),
              "DDR collides with ACL_MEM_MALLOC_HUGE_ONLY_P2P");

struct ExpectedMemType
{
    const char *name;
    MkiRtMemType memType;
    aclrtMemMallocPolicy policy;
};

// The explicit mapping, pinned one row per MkiRtMemType. Every policy below is a real
// aclrtMemMallocPolicy enumerator. A numeric cast of memType is the old bug; only DEFAULT (0)
// happens to match its policy value.
const ExpectedMemType kExpectedMemTypes[] = {
    {"DEFAULT", MKIRT_MEM_DEFAULT, ACL_MEM_MALLOC_HUGE_FIRST},
    {"HBM", MKIRT_MEM_HBM, ACL_MEM_TYPE_HIGH_BAND_WIDTH},
    {"DDR", MKIRT_MEM_DDR, ACL_MEM_TYPE_LOW_BAND_WIDTH},
    {"P2P_HBM", MKIRT_MEM_P2P_HBM, ACL_MEM_MALLOC_HUGE_FIRST_P2P},
    {"P2P_DDR", MKIRT_MEM_P2P_DDR, ACL_MEM_MALLOC_HUGE_FIRST_P2P},
    {"RDMA_HBM", MKIRT_MEM_RDMA_HBM, ACL_MEM_MALLOC_HUGE_FIRST},
    {"SPM", MKIRT_MEM_SPM, ACL_MEM_MALLOC_HUGE_FIRST},
    {"DDR_NC", MKIRT_MEM_DDR_NC, ACL_MEM_MALLOC_HUGE_FIRST},
    {"TS_4G", MKIRT_MEM_TS_4G, ACL_MEM_MALLOC_HUGE_FIRST},
    {"TS", MKIRT_MEM_TS, ACL_MEM_MALLOC_HUGE_FIRST},
    {"HOST", MKIRT_MEM_HOST, ACL_MEM_MALLOC_HUGE_FIRST},
    {"RESERVED", MKIRT_MEM_RESERVED, ACL_MEM_MALLOC_HUGE_FIRST},
    {"L1", MKIRT_MEM_L1, ACL_MEM_MALLOC_HUGE_FIRST},
    {"L2", MKIRT_MEM_L2, ACL_MEM_MALLOC_HUGE_FIRST},
};

TEST(MemMallocPolicyTest, EveryMemTypeHasExplicitPolicy)
{
    for (const auto &item : kExpectedMemTypes)
    {
        SCOPED_TRACE(item.name);
        aclrtMemMallocPolicy policy = ACL_MEM_MALLOC_HUGE1G_ONLY_P2P;
        EXPECT_EQ(MkiRtMemTypeToAclPolicy(item.memType, &policy), MKIRT_SUCCESS);
        EXPECT_EQ(policy, item.policy);
    }
}

// Every value handed to aclrtMalloc must be a real aclrtMemMallocPolicy enumerator, never a bit
// combination that happens to look like one.
TEST(MemMallocPolicyTest, EveryPolicyIsARealEnumerator)
{
    const aclrtMemMallocPolicy kEnumerators[] = {
        ACL_MEM_MALLOC_HUGE_FIRST,     ACL_MEM_MALLOC_HUGE_ONLY,           ACL_MEM_MALLOC_NORMAL_ONLY,
        ACL_MEM_MALLOC_HUGE_FIRST_P2P, ACL_MEM_MALLOC_HUGE_ONLY_P2P,       ACL_MEM_MALLOC_NORMAL_ONLY_P2P,
        ACL_MEM_MALLOC_HUGE1G_ONLY,    ACL_MEM_MALLOC_HUGE1G_ONLY_P2P,     ACL_MEM_TYPE_LOW_BAND_WIDTH,
        ACL_MEM_TYPE_HIGH_BAND_WIDTH,  ACL_MEM_ACCESS_USER_SPACE_READONLY,
    };
    for (const auto &item : kExpectedMemTypes)
    {
        SCOPED_TRACE(item.name);
        aclrtMemMallocPolicy policy = ACL_MEM_MALLOC_HUGE1G_ONLY;
        ASSERT_EQ(MkiRtMemTypeToAclPolicy(item.memType, &policy), MKIRT_SUCCESS);
        bool isEnumerator = false;
        for (aclrtMemMallocPolicy candidate : kEnumerators)
        {
            if (static_cast<uint32_t>(candidate) == static_cast<uint32_t>(policy))
            {
                isEnumerator = true;
                break;
            }
        }
        EXPECT_TRUE(isEnumerator) << "policy 0x" << std::hex << static_cast<uint32_t>(policy)
                                  << " is not an aclrtMemMallocPolicy enumerator";
    }
}

TEST(MemMallocPolicyTest, SupportedPoliciesDifferFromNumericCast)
{
    for (const auto &item : kExpectedMemTypes)
    {
        SCOPED_TRACE(item.name);
        aclrtMemMallocPolicy policy = ACL_MEM_MALLOC_HUGE1G_ONLY_P2P;
        ASSERT_EQ(MkiRtMemTypeToAclPolicy(item.memType, &policy), MKIRT_SUCCESS);
        // The old code passed memType through static_cast<aclrtMemMallocPolicy>. That value is
        // the memType itself, and it is not an enumerator for most kinds.
        if (static_cast<uint32_t>(item.memType) == static_cast<uint32_t>(ACL_MEM_MALLOC_HUGE_FIRST))
        {
            EXPECT_EQ(static_cast<uint32_t>(policy), static_cast<uint32_t>(item.memType));
            continue;
        }
        EXPECT_NE(static_cast<uint32_t>(policy), static_cast<uint32_t>(item.memType));
    }
}

TEST(MemMallocPolicyTest, RejectsValuesOutsideEnum)
{
    // Values that are not MkiRtMemType members must fail instead of silently allocating.
    const MkiRtMemType kUnknownTypes[] = {
        static_cast<MkiRtMemType>(0x1),
        static_cast<MkiRtMemType>(0x5),
        static_cast<MkiRtMemType>(0x200),
        static_cast<MkiRtMemType>(0xFFFF),
        static_cast<MkiRtMemType>(MKIRT_MEM_RESERVED + 1),
    };
    for (MkiRtMemType memType : kUnknownTypes)
    {
        SCOPED_TRACE(static_cast<int>(memType));
        aclrtMemMallocPolicy policy = ACL_MEM_MALLOC_HUGE_ONLY;
        EXPECT_EQ(MkiRtMemTypeToAclPolicy(memType, &policy), MKIRT_ERROR_PARA_CHECK_FAIL);
        EXPECT_EQ(policy, ACL_MEM_MALLOC_HUGE_ONLY);  // output must be untouched on failure
    }
    EXPECT_EQ(MkiRtMemTypeToAclPolicy(MKIRT_MEM_HBM, nullptr), MKIRT_ERROR_PARA_CHECK_FAIL);
}

TEST(MemMallocPolicyTest, MallocRejectsInvalidType)
{
    EXPECT_EQ(MkiRtMemMallocDevice(nullptr, kAllocSize, MKIRT_MEM_HBM), MKIRT_ERROR_PARA_CHECK_FAIL);

    void *devPtr = reinterpret_cast<void *>(static_cast<uintptr_t>(0x1));
    EXPECT_EQ(MkiRtMemMallocDevice(&devPtr, kAllocSize, static_cast<MkiRtMemType>(0x200)), MKIRT_ERROR_PARA_CHECK_FAIL);
    EXPECT_EQ(devPtr, reinterpret_cast<void *>(static_cast<uintptr_t>(0x1)));
}

bool PageSizeOfPolicy(aclrtMemMallocPolicy policy, uint32_t *pageSize)
{
    void *ptr = nullptr;
    if (aclrtMalloc(&ptr, kAllocSize, policy) != ACL_SUCCESS || ptr == nullptr)
    {
        return false;
    }
    aclrtPtrAttributes attr{};
    aclError ret = aclrtPointerGetAttributes(ptr, &attr);
    aclrtFree(ptr);
    if (ret != ACL_SUCCESS)
    {
        return false;
    }
    *pageSize = attr.pageSize;
    return true;
}

TEST(MemMallocPolicyTest, DeviceAllocatorMatchesPolicy)
{
    if (MkiRtDeviceSetCurrent(0) != MKIRT_SUCCESS)
    {
        GTEST_SKIP() << "device is unavailable";
    }

    for (const auto &item : kExpectedMemTypes)
    {
        SCOPED_TRACE(item.name);
        uint32_t expectPage = 0;
        bool policyOk = PageSizeOfPolicy(item.policy, &expectPage);
        void *devPtr = nullptr;
        int st = MkiRtMemMallocDevice(&devPtr, kAllocSize, item.memType);
        if (!policyOk)
        {
            EXPECT_NE(st, MKIRT_SUCCESS);
            if (st == MKIRT_SUCCESS)
            {
                MkiRtMemFreeDevice(devPtr);
            }
            continue;
        }
        ASSERT_EQ(st, MKIRT_SUCCESS);
        ASSERT_NE(devPtr, nullptr);
        aclrtPtrAttributes attr{};
        ASSERT_EQ(aclrtPointerGetAttributes(devPtr, &attr), ACL_SUCCESS);
        EXPECT_EQ(attr.pageSize, expectPage);

        // Compare against the old numeric cast. Only HBM and DDR land on a different real
        // enumerator whose page size can differ from the mapped policy.
        if (item.memType == MKIRT_MEM_HBM || item.memType == MKIRT_MEM_DDR)
        {
            uint32_t legacyPage = 0;
            const auto legacyCast = static_cast<aclrtMemMallocPolicy>(item.memType);
            if (PageSizeOfPolicy(legacyCast, &legacyPage) && legacyPage != expectPage)
            {
                EXPECT_NE(attr.pageSize, legacyPage);
            }
        }
        EXPECT_EQ(MkiRtMemFreeDevice(devPtr), MKIRT_SUCCESS);
    }
    EXPECT_EQ(MkiRtDeviceResetCurrent(0), MKIRT_SUCCESS);
}

// Kinds without a dedicated ACL memory-type flag still get usable default device memory.
TEST(MemMallocPolicyTest, DeviceAllocatorUsesDefaultPoolForKindsWithoutAclFlag)
{
    if (MkiRtDeviceSetCurrent(0) != MKIRT_SUCCESS)
    {
        GTEST_SKIP() << "device is unavailable";
    }

    uint32_t expectPage = 0;
    const bool policyOk = PageSizeOfPolicy(ACL_MEM_MALLOC_HUGE_FIRST, &expectPage);
    int checked = 0;
    for (const auto &item : kExpectedMemTypes)
    {
        // DEFAULT is the same policy by definition. HBM, DDR and P2P carry their own flag.
        if (item.memType == MKIRT_MEM_DEFAULT || item.policy != ACL_MEM_MALLOC_HUGE_FIRST)
        {
            continue;
        }
        SCOPED_TRACE(item.name);
        ++checked;
        void *devPtr = nullptr;
        int st = MkiRtMemMallocDevice(&devPtr, kAllocSize, item.memType);
        if (!policyOk)
        {
            if (st == MKIRT_SUCCESS)
            {
                MkiRtMemFreeDevice(devPtr);
            }
            continue;
        }
        ASSERT_EQ(st, MKIRT_SUCCESS);
        ASSERT_NE(devPtr, nullptr);
        aclrtPtrAttributes attr{};
        ASSERT_EQ(aclrtPointerGetAttributes(devPtr, &attr), ACL_SUCCESS);
        EXPECT_EQ(attr.pageSize, expectPage);
        EXPECT_EQ(MkiRtMemFreeDevice(devPtr), MKIRT_SUCCESS);
    }
    EXPECT_GT(checked, 0);
    EXPECT_EQ(MkiRtDeviceResetCurrent(0), MKIRT_SUCCESS);
}
}  // namespace Mki
