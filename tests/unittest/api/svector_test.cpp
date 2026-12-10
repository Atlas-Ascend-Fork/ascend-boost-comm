/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "mki/utils/SVector/SVector.h"

#include <gtest/gtest.h>

#include <thread>

#include "mki/utils/log/log.h"

namespace Mki
{
TEST(SVectorTest, all)
{
    Mki::SVector<int, 32> ints;
    Mki::SVector<int, 48> ints1;
    Mki::SVector<int> ints2;
    Mki::SVector<int, 48> ints3;
    ASSERT_EQ(ints.size(), 0);
    ints.push_back(4);
    ints1.push_back(3);
    ints2.push_back(2);
    ints3.push_back(1);
    ASSERT_EQ(ints.size(), 1);
    ints.emplace_back(4);
    ASSERT_EQ(ints.size(), 2);
    ints.resize(5);
    ASSERT_EQ(ints.size(), 5);
    try
    {
        ints.resize(64);
    }
    catch (const std::exception &e)
    {
    }
}

TEST(SVectorTest, InitializerList)
{
    Mki::SVector<int> ints = {3, 4, 5};
    ASSERT_EQ(ints.size(), 3);
    ASSERT_EQ(ints[0], 3);
    ASSERT_EQ(ints[1], 4);
    ASSERT_EQ(ints[2], 5);
}

TEST(SVectorTest, InitializerListConstructor)
{
    Mki::SVector<int, 5> v1{1, 2, 3};
    EXPECT_EQ(v1.size(), 3);
    EXPECT_EQ(v1[0], 1);
    EXPECT_EQ(v1[1], 2);
    EXPECT_EQ(v1[2], 3);
    Mki::SVector<std::string, 3> v2{"hello", "world"};
    EXPECT_EQ(v2.size(), 2);
    EXPECT_EQ(v2[0], "hello");
    EXPECT_EQ(v2[1], "world");
    try
    {
        Mki::SVector<int, 2>{1, 2, 3};
    }
    catch (const std::exception &e)
    {
    }
}

TEST(SVectorTest, Constructor)
{
    Mki::SVector<int, 5> v1(3, 42);
    EXPECT_EQ(v1.size(), 3);
    EXPECT_EQ(v1[0], 42);
    EXPECT_EQ(v1[1], 42);
    EXPECT_EQ(v1[2], 42);
    Mki::SVector<int, 5> v2(4);
    EXPECT_EQ(v2.size(), 4);
    EXPECT_EQ(v2[0], 0);
    EXPECT_EQ(v2[1], 0);
    EXPECT_EQ(v2[2], 0);
    EXPECT_EQ(v2[3], 0);
    try
    {
        Mki::SVector<int, 5>(6);
    }
    catch (const std::exception &e)
    {
    }
}

TEST(PushBackTest, push_back)
{
    Mki::SVector<int, 1> ints;
    ints.push_back(10);
    EXPECT_EQ(ints.size(), 1);
    int i;
    try
    {
        for (i = 0; i < 47; i++)
        {
            ints.push_back(i);
        }
    }
    catch (const std::exception &e)
    {
    }
}

TEST(PushBackTest, emplace_back)
{
    Mki::SVector<int, 48> ints;
    ints.resize(48);
    try
    {
        ints.emplace_back(5);
    }
    catch (const std::exception &e)
    {
    }
}

TEST(PushBackTest, EraseOutOfrange)
{
    Mki::SVector<int, 48> ints;
    ints.push_back(4);
    try
    {
        ints.erase(ints.begin() + 1);
    }
    catch (const std::exception &e)
    {
    }
}

TEST(OperatorTest, AccessElementOutOfBounds)
{
    Mki::SVector<int, 5> v1(3, 42);
    v1.resize(0);
    EXPECT_THROW(v1[3], std::out_of_range);
    EXPECT_THROW(v1[10], std::out_of_range);
}

TEST(SVectorTest, InsertValueReferencingElementAfterPos)
{
    Mki::SVector<int, 8> byPointer{1, 2, 3};
    int *inserted = byPointer.insert(byPointer.begin(), byPointer[byPointer.size() - 1]);
    EXPECT_EQ(byPointer.size(), 4);
    EXPECT_EQ(inserted, byPointer.begin());
    EXPECT_EQ(byPointer[0], 3);
    EXPECT_EQ(byPointer[1], 1);
    EXPECT_EQ(byPointer[2], 2);
    EXPECT_EQ(byPointer[3], 3);

    Mki::SVector<int, 8> byIndex{1, 2, 3};
    byIndex.insert(static_cast<std::size_t>(0), byIndex[2]);
    EXPECT_EQ(byIndex.size(), 4);
    EXPECT_EQ(byIndex[0], 3);
    EXPECT_EQ(byIndex[1], 1);
    EXPECT_EQ(byIndex[2], 2);
    EXPECT_EQ(byIndex[3], 3);

    Mki::SVector<int, 8> middle{1, 2, 3};
    middle.insert(static_cast<std::size_t>(1), middle[2]);
    EXPECT_EQ(middle.size(), 4);
    EXPECT_EQ(middle[0], 1);
    EXPECT_EQ(middle[1], 3);
    EXPECT_EQ(middle[2], 2);
    EXPECT_EQ(middle[3], 3);
}

TEST(SVectorTest, InsertExistingAndExternalValue)
{
    Mki::SVector<int, 8> atPos{1, 2, 3};
    atPos.insert(static_cast<std::size_t>(2), atPos[2]);
    EXPECT_EQ(atPos.size(), 4);
    EXPECT_EQ(atPos[0], 1);
    EXPECT_EQ(atPos[1], 2);
    EXPECT_EQ(atPos[2], 3);
    EXPECT_EQ(atPos[3], 3);

    Mki::SVector<int, 8> beforePos{1, 2, 3};
    beforePos.insert(static_cast<std::size_t>(0), beforePos[0]);
    EXPECT_EQ(beforePos.size(), 4);
    EXPECT_EQ(beforePos[0], 1);
    EXPECT_EQ(beforePos[1], 1);
    EXPECT_EQ(beforePos[2], 2);
    EXPECT_EQ(beforePos[3], 3);

    Mki::SVector<int, 8> external{1, 2, 3};
    int value = 9;
    int *inserted = external.insert(external.begin(), value);
    EXPECT_EQ(inserted, external.begin());
    EXPECT_EQ(external.size(), 4);
    EXPECT_EQ(external[0], 9);
    EXPECT_EQ(external[1], 1);
    EXPECT_EQ(external[2], 2);
    EXPECT_EQ(external[3], 3);

    Mki::SVector<int, 8> atEnd{1, 2, 3};
    atEnd.insert(atEnd.end(), atEnd[0]);
    EXPECT_EQ(atEnd.size(), 4);
    EXPECT_EQ(atEnd[0], 1);
    EXPECT_EQ(atEnd[1], 2);
    EXPECT_EQ(atEnd[2], 3);
    EXPECT_EQ(atEnd[3], 1);

    Mki::SVector<std::string, 8> words{"a", "b", "c"};
    words.insert(words.begin(), words[words.size() - 1]);
    EXPECT_EQ(words.size(), 4);
    EXPECT_EQ(words[0], "c");
    EXPECT_EQ(words[1], "a");
    EXPECT_EQ(words[2], "b");
    EXPECT_EQ(words[3], "c");
}

TEST(SVectorTest, EraseRangeReturnsFirstRemainingElement)
{
    Mki::SVector<int, 8> v1{1, 2, 3, 4};
    auto it = v1.erase(v1.begin() + 1, v1.begin() + 2);
    ASSERT_EQ(v1.size(), 3U);
    EXPECT_EQ(v1[0], 1);
    EXPECT_EQ(v1[1], 3);
    EXPECT_EQ(v1[2], 4);
    EXPECT_EQ(it, v1.begin() + 1);
    EXPECT_EQ(*it, 3);

    Mki::SVector<int, 8> v2{10, 20, 30, 40, 50};
    auto it2 = v2.erase(v2.begin() + 1, v2.begin() + 3);
    ASSERT_EQ(v2.size(), 3U);
    EXPECT_EQ(it2, v2.begin() + 1);
    EXPECT_EQ(*it2, 40);

    auto itEmpty = v2.erase(v2.begin() + 1, v2.begin() + 1);
    EXPECT_EQ(v2.size(), 3U);
    EXPECT_EQ(itEmpty, v2.begin() + 1);
    EXPECT_EQ(*itEmpty, 40);

    auto itEnd = v2.erase(v2.begin() + 1, v2.end());
    EXPECT_EQ(v2.size(), 1U);
    EXPECT_EQ(itEnd, v2.end());
}
}  // namespace Mki
