/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef MKI_UTILS_RT_BACKEND_MEM_POLICY_H
#define MKI_UTILS_RT_BACKEND_MEM_POLICY_H
#include <acl/acl.h>

#include "mki/utils/rt/base/types.h"

namespace Mki
{
// Map a MkiRtMemType onto an aclrtMemMallocPolicy enumerator. Values outside the enum return
// MKIRT_ERROR_PARA_CHECK_FAIL and leave *policy unchanged.
int MkiRtMemTypeToAclPolicy(MkiRtMemType memType, aclrtMemMallocPolicy *policy);
}  // namespace Mki
#endif
