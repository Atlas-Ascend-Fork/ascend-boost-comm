/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "mki/utils/bin_file/bin_file.h"
#include "mki/utils/file_system/file_system.h"

namespace Mki
{
TEST(BinFileTest, all)
{
    {
        BinFile binFile;
        binFile.AddAttr("attr1", "3");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("1.bin");
    }
    {
        BinFile binFile;
        binFile.Read("1.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 1);
        EXPECT_EQ(attrMap[0].second, "3");

        std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objMap;
        binFile.GetAllObjects(objMap);
        EXPECT_EQ(objMap.size(), 1);
        EXPECT_EQ(objMap[0].second.second, 10);
        FileSystem::DeleteFile("1.bin");
    }
}

TEST(BinFileTest, all0)
{
    {
        BinFile binFile;
        binFile.AddAttr("attr1", "3");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("2.bin");
    }
    {
        BinFile binFile;
        binFile.Read("2.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 1);
        EXPECT_EQ(attrMap[0].second, "3");

        std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objMap;
        binFile.GetAllObjects(objMap);
        EXPECT_EQ(objMap.size(), 1);
        EXPECT_EQ(objMap[0].second.second, 10);
        FileSystem::DeleteFile("2.bin");
    }
}

TEST(BinFileTest, all1)
{
    {
        BinFile binFile;
        binFile.AddAttr("attr1", "3");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("3.bin");
    }
    {
        BinFile binFile;
        binFile.Read("3.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 1);
        EXPECT_EQ(attrMap[0].second, "3");

        std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objMap;
        binFile.GetAllObjects(objMap);
        EXPECT_EQ(objMap.size(), 1);
        EXPECT_EQ(objMap[0].second.second, 10);
        FileSystem::DeleteFile("3.bin");
    }
}

TEST(CheckNameTest, EmptyName)
{
    BinFile file;
    std::string name = "";
    const std::string value = "1";
    Status status = file.AddAttr(name, value);
    EXPECT_FALSE(status.Ok());
    EXPECT_EQ(file.AddAttr(name, value).Ok(), false);
}

TEST(CheckNameTest, NameStartsWithDollar)
{
    BinFile file;
    std::string name = "$John";
    const std::string value = "1";
    Status status = file.AddAttr(name, value);
    EXPECT_FALSE(status.Ok());
    EXPECT_EQ(file.AddAttr(name, value).Ok(), false);
}

TEST(CheckNameTest, ValidName)
{
    BinFile file;
    std::string name = "John";
    const std::string value = "1";
    Status result = file.AddAttr(name, value);
    EXPECT_TRUE(result.Ok());
}

TEST(CheckNameTest, ValidName0)
{
    BinFile file;
    std::string name = "test_object";
    uint64_t objLen = 0;
    std::vector<char> objBuffer(1, 'a');
    Status status = file.AddObject(name, objBuffer.data(), objLen);
    EXPECT_EQ(status.Ok(), true);
}

TEST(CheckNameTest, ValidName2)
{
    BinFile file;
    std::string name = "John";
    const std::string value = "1";
    Status result = file.AddAttr(name, value);
    EXPECT_TRUE(result.Ok());
    result = file.AddAttr(name, value);
    EXPECT_EQ(result.Message(), "attr:John already exists");
}

TEST(CheckNameTest, Read)
{
    BinFile file;
    std::string name = "test_object";
    Status result = file.Read(name);
    EXPECT_EQ(result.Ok(), false);
}

TEST(FileSystemTest, Write)
{
    BinFile file;
    std::string dirPath = "";
    Status result = file.Write(dirPath);
    EXPECT_EQ(result.Message(), "open file fail");
}

TEST(BinFileTest, invalidChar)
{
    {
        BinFile binFile;
        binFile.AddAttr("$asd", "3");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("1.bin");
    }
    {
        BinFile binFile;
        binFile.Read("1.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 0);
    }
}

TEST(BinFileTest, emptyChar)
{
    {
        BinFile binFile;
        binFile.AddAttr("", "3");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("1.bin");
    }
    {
        BinFile binFile;
        binFile.Read("1.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 0);
    }
}

TEST(BinFileTest, exceedMaxLen)
{
    {
        BinFile binFile;
        std::string name(300, ' ');
        binFile.AddAttr(name, "s");
        char objBuffer[10];
        binFile.AddObject("obj1", objBuffer, sizeof(objBuffer));
        binFile.Write("1.bin");
    }
    {
        BinFile binFile;
        binFile.Read("1.bin");
        std::vector<std::pair<std::string, std::string>> attrMap;
        binFile.GetAllAttrs(attrMap);
        EXPECT_EQ(attrMap.size(), 0);
    }
}

TEST(BinFileTest, changeObjectLength)
{
    {
        std::string binData;
        binData.append("$Version=1.0\n");
        binData.append("$Object.Length=3\n");
        binData.append("$Object.Tactic1=0,3\n");
        binData.append("Tactic1.CompileInfo=111\n");
        binData.append("$Object.Length=1\n");
        binData.append("$End=1\n");
        FileSystem::WriteFile(binData.data(), binData.size(), "4.bin");
    }
    {
        BinFile binFile;
        Status status = binFile.Read("4.bin");
        EXPECT_FALSE(status.Ok());
        FileSystem::DeleteFile("4.bin");
    }
}

namespace
{
class BinFileParseTest : public testing::Test
{
   protected:
    void SetUp() override
    {
        char directory[] = "/tmp/mki_binfile_parse_XXXXXX";
        const char *created = mkdtemp(directory);
        ASSERT_NE(created, nullptr);
        directory_ = created;
    }

    void TearDown() override
    {
        if (directory_.empty())
        {
            return;
        }
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error);
    }

    std::string MakeFile(const std::string &name, const std::string &content) const
    {
        const std::string path = directory_ + "/" + name;
        EXPECT_TRUE(FileSystem::WriteFile(content.data(), content.size(), path));
        return path;
    }

    std::string directory_;
};

// $Object.Length 必须是完整的十进制数，尾随字符不能被截断后静默通过。
TEST_F(BinFileParseTest, RejectsTrailingCharsInObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=3abc\n$Object.object0=0,3\n$End=1\nABC";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_trailing.bin", content)).Ok());
}

// 没有任何数字字符的长度不能被当作 0。
TEST_F(BinFileParseTest, RejectsNonNumericObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=abc\n$End=1\n";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_nan.bin", content)).Ok());
}

// 前导负号要直接拒绝。
TEST_F(BinFileParseTest, RejectsNegativeObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=-3\n$End=1\n";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_negative.bin", content)).Ok());
}

// 前导正号同样拒绝，与写入端 std::to_string 的格式一致。
TEST_F(BinFileParseTest, RejectsSignedObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=+3\n$End=1\n";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_signed.bin", content)).Ok());
}

// 重复的 $Object.Length 要在这一行结束解析，不能继续读到 $End 后返回成功。
TEST_F(BinFileParseTest, RejectsRepeatedObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=3\n$Object.Length=3\n$End=1\nABC";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_repeated.bin", content)).Ok());
}

// 一行里不是恰好一个等号时要结束解析。
TEST_F(BinFileParseTest, RejectsInvalidHeaderLine)
{
    const std::string content = "$Version=1.0\nnot a valid line\n$End=1\n";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("invalid_line.bin", content)).Ok());
}

// 超出 uint64_t 的溢出要拒绝。
TEST_F(BinFileParseTest, RejectsOverflowObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=99999999999999999999999\n$End=1\n";
    BinFile binFile;
    EXPECT_FALSE(binFile.Read(MakeFile("length_overflow.bin", content)).Ok());
}

// 头部声明的正文长于文件实际剩余字节时，Read 必须失败。
TEST_F(BinFileParseTest, RejectsTruncatedPayload)
{
    const std::string content = "$Version=1.0\n$Object.Length=5\n$Object.object0=0,3\n$Object.object1=3,2\n$End=1\nABC";
    BinFile binFile;
    const Status status = binFile.Read(MakeFile("truncated.bin", content));
    EXPECT_FALSE(status.Ok());
    EXPECT_EQ(status.Message(), "Failed to parse binary from bin file");
}

// 合法文件仍要能读通，正文逐字节一致。
TEST_F(BinFileParseTest, AcceptsValidFile)
{
    const std::string content =
        "$Version=1.0\n$Object.Count=2\n$Object.Length=5\n"
        "$Object.object0=0,3\n$Object.object1=3,2\n$End=1\nABCDE";
    BinFile binFile;
    ASSERT_TRUE(binFile.Read(MakeFile("valid.bin", content)).Ok());

    std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objects;
    binFile.GetAllObjects(objects);
    ASSERT_EQ(objects.size(), 2U);
    EXPECT_EQ(objects[0].first, "object0");
    EXPECT_EQ(std::string(objects[0].second.first, objects[0].second.first + objects[0].second.second), "ABC");
    EXPECT_EQ(objects[1].first, "object1");
    EXPECT_EQ(std::string(objects[1].second.first, objects[1].second.first + objects[1].second.second), "DE");
}

// 空正文是合法输入。
TEST_F(BinFileParseTest, AcceptsZeroObjectLength)
{
    const std::string content = "$Version=1.0\n$Object.Length=0\n$End=1\n";
    BinFile binFile;
    ASSERT_TRUE(binFile.Read(MakeFile("empty_payload.bin", content)).Ok());

    std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objects;
    binFile.GetAllObjects(objects);
    EXPECT_TRUE(objects.empty());
}

// 按十进制解释，前导 0 不表示八进制。
TEST_F(BinFileParseTest, InterpretsLeadingZerosAsDecimal)
{
    const std::string content = "$Version=1.0\n$Object.Length=005\n$Object.object0=00,05\n$End=1\nABCDE";
    BinFile binFile;
    ASSERT_TRUE(binFile.Read(MakeFile("leading_zero.bin", content)).Ok());

    std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objects;
    binFile.GetAllObjects(objects);
    ASSERT_EQ(objects.size(), 1U);
    EXPECT_EQ(std::string(objects[0].second.first, objects[0].second.first + objects[0].second.second), "ABCDE");
}

// Write 写出的文件必须能被 Read 读回。
TEST_F(BinFileParseTest, RoundTripsWrittenFile)
{
    const std::string path = directory_ + "/round_trip.bin";
    std::string payload = "0123456789";
    {
        BinFile writer;
        ASSERT_TRUE(writer.AddAttr("attr1", "3").Ok());
        ASSERT_TRUE(writer.AddObject("obj1", payload.data(), payload.size()).Ok());
        ASSERT_TRUE(writer.Write(path).Ok());
    }
    {
        BinFile reader;
        ASSERT_TRUE(reader.Read(path).Ok());
        std::vector<std::pair<std::string, std::pair<char *, uint64_t>>> objects;
        reader.GetAllObjects(objects);
        ASSERT_EQ(objects.size(), 1U);
        EXPECT_EQ(std::string(objects[0].second.first, objects[0].second.first + objects[0].second.second), payload);
    }
}
}  // namespace
}  // namespace Mki
