/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "mki_loader/op_register.h"

#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "mki/utils/platform/platform_info.h"

namespace Mki
{
namespace
{
class TestReloadKernel : public KernelBase
{
   public:
    explicit TestReloadKernel(const std::string &name) : KernelBase(name, nullptr)
    {
        SetKernelSelfCreator(*this, [name]() { return new (std::nothrow) TestReloadKernel(name); });
    }
};

namespace AicpuTest
{
class TestAicpuKernel : public AicpuKernelBase
{
   public:
    using AicpuKernelBase::AicpuKernelBase;
};

// Keep this test kernel out of the process-wide loader registry.
struct AicpuKernelRegister
{
    AicpuKernelRegister(const char *, const char *, NewAicpuKernelFunc) {}
};
constexpr const char *OperationPlaceHolder = "TestAicpuOp";
REG_AICPU_KERNEL_BASE(TestAicpuKernel);
}  // namespace AicpuTest

class TestReloadOperation : public OperationBase
{
   public:
    explicit TestReloadOperation(const std::string &name) : OperationBase(name) {}

    Kernel *GetBestKernel(const LaunchParam &launchParam) const override
    {
        (void)launchParam;
        return nullptr;
    }

   protected:
    Status InferShapeImpl(const LaunchParam &launchParam, SVector<Tensor> &outTensors) const override
    {
        (void)launchParam;
        (void)outTensors;
        return Status::OkStatus();
    }
};

Operation *g_reloadOp1 = nullptr;
Operation *g_reloadOp2 = nullptr;

Operation *CreateReloadOp1() { return g_reloadOp1; }
Operation *CreateReloadOp2() { return g_reloadOp2; }
Operation *CreateNullOp() { return nullptr; }

struct TestOpSchedule : public OpScheduleBase
{
    OperationCreators opCreators_;
    KernelCreators kerCreators_;
    AicpuKernelCreators aicpuKerCreators_;
    BinaryBasicInfoMap binMap_;

    void LoadInitial() { AddAllOperations(opCreators_, kerCreators_, aicpuKerCreators_, binMap_); }
    void Reload() { UpdateLoaderBinary(opCreators_, kerCreators_, aicpuKerCreators_, binMap_); }
};

class OpScheduleBaseTest : public ::testing::Test
{
   protected:
    void TearDown() override
    {
        g_reloadOp1 = nullptr;
        g_reloadOp2 = nullptr;
    }
};
}  // namespace

TEST(OpRegisterTest, Base)
{
    std::vector<std::string> opList;
    auto &operationCreators = OpSpace::OperationRegister::GetOperationCreators();
    auto &kernelCreators = OpSpace::KernelRegister::GetKernelCreators();
    (void)operationCreators;
    (void)kernelCreators;
}

TEST_F(OpScheduleBaseTest, UpdateLoaderBinaryNullLoaderDoesNotCrash)
{
    TestOpSchedule schedule;
    schedule.Reload();
    EXPECT_TRUE(schedule.GetAllOperations().empty());
    EXPECT_EQ(schedule.GetOperationByName("missing"), nullptr);
    EXPECT_EQ(schedule.GetKernelInstance("missing"), nullptr);
}

TEST_F(OpScheduleBaseTest, UpdateLoaderBinarySyncsReloadedOperationsAndKernels)
{
    if (PlatformInfo::Instance().GetPlatformName() == "unrecognized")
    {
        GTEST_SKIP() << "platform is unrecognized";
    }

    TestReloadKernel kernel1("TestReloadKernel1");
    TestReloadKernel kernel2("TestReloadKernel2");
    TestReloadOperation op1Initial("TestReloadOp1");
    TestReloadOperation op1Reloaded("TestReloadOp1");
    TestReloadOperation op2("TestReloadOp2");
    op1Reloaded.AddKernel("TestReloadKernel1", &kernel1);
    op2.AddKernel("TestReloadKernel2", &kernel2);

    g_reloadOp1 = &op1Initial;
    g_reloadOp2 = &op2;

    TestOpSchedule schedule;
    schedule.opCreators_.push_back(CreateReloadOp1);
    schedule.LoadInitial();

    EXPECT_EQ(schedule.GetAllOperations().size(), 1U);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp1"), &op1Initial);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp2"), nullptr);
    EXPECT_EQ(schedule.GetKernelInstance("TestReloadKernel1"), nullptr);
    EXPECT_EQ(schedule.GetKernelInstance("TestReloadKernel2"), nullptr);

    g_reloadOp1 = &op1Reloaded;
    schedule.opCreators_.push_back(CreateReloadOp2);
    schedule.Reload();

    EXPECT_EQ(schedule.GetAllOperations().size(), 2U);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp1"), &op1Reloaded);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp2"), &op2);
    std::unique_ptr<Kernel> k1(schedule.GetKernelInstance("TestReloadKernel1"));
    ASSERT_NE(k1, nullptr);
    EXPECT_EQ(k1->GetName(), "TestReloadKernel1");
    std::unique_ptr<Kernel> k2(schedule.GetKernelInstance("TestReloadKernel2"));
    ASSERT_NE(k2, nullptr);
    EXPECT_EQ(k2->GetName(), "TestReloadKernel2");

    schedule.Reload();
    EXPECT_EQ(schedule.GetAllOperations().size(), 2U);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp1"), &op1Reloaded);
    EXPECT_EQ(schedule.GetOperationByName("TestReloadOp2"), &op2);
}

TEST_F(OpScheduleBaseTest, UpdateLoaderBinaryKeepsExistingEntriesOnReloadFailure)
{
    if (PlatformInfo::Instance().GetPlatformName() == "unrecognized")
    {
        GTEST_SKIP() << "platform is unrecognized";
    }

    TestReloadKernel kernel1("TestFailReloadKernel1");
    TestReloadOperation op1("TestFailReloadOp1");
    op1.AddKernel("TestFailReloadKernel1", &kernel1);
    g_reloadOp1 = &op1;

    TestOpSchedule schedule;
    schedule.opCreators_.push_back(CreateReloadOp1);
    schedule.LoadInitial();

    schedule.opCreators_.push_back(CreateNullOp);
    schedule.Reload();

    EXPECT_EQ(schedule.GetAllOperations().size(), 1U);
    EXPECT_EQ(schedule.GetOperationByName("TestFailReloadOp1"), &op1);
    std::unique_ptr<Kernel> k1(schedule.GetKernelInstance("TestFailReloadKernel1"));
    ASSERT_NE(k1, nullptr);
    EXPECT_EQ(k1->GetName(), "TestFailReloadKernel1");
}

TEST_F(OpScheduleBaseTest, ConcurrentAicpuRegistrationAndClone)
{
    if (PlatformInfo::Instance().GetPlatformName() == "unrecognized")
    {
        GTEST_SKIP() << "platform is unrecognized";
    }

    const auto *kernel = AicpuTest::GetAicpuKernelTestAicpuKernel();
    TestReloadOperation op("TestAicpuOp");
    op.AddKernel("TestAicpuKernel", kernel);
    g_reloadOp1 = &op;
    TestOpSchedule schedule;
    schedule.opCreators_.push_back(CreateReloadOp1);
    schedule.LoadInitial();
    std::thread registration(
        [kernel]()
        {
            for (int i = 0; i < 1000; ++i)
            {
                EXPECT_EQ(AicpuTest::GetAicpuKernelTestAicpuKernel(), kernel);
            }
        });
    for (int i = 0; i < 1000; ++i)
    {
        std::unique_ptr<Kernel> clone(schedule.GetKernelInstance("TestAicpuKernel"));
        EXPECT_NE(clone, nullptr);
    }
    registration.join();
}

TEST_F(OpScheduleBaseTest, ConcurrentQueriesAndUpdateLoaderBinary)
{
    if (PlatformInfo::Instance().GetPlatformName() == "unrecognized")
    {
        GTEST_SKIP() << "platform is unrecognized";
    }

    TestReloadKernel kernel1("TestConcurrentKernel1");
    TestReloadKernel kernel2("TestConcurrentKernel2");
    TestReloadOperation op1("TestConcurrentOp1");
    TestReloadOperation op2("TestConcurrentOp2");
    op1.AddKernel("TestConcurrentKernel1", &kernel1);
    op2.AddKernel("TestConcurrentKernel2", &kernel2);
    g_reloadOp1 = &op1;
    g_reloadOp2 = &op2;

    TestOpSchedule schedule;
    schedule.opCreators_.push_back(CreateReloadOp1);
    schedule.LoadInitial();

    std::atomic<bool> done{false};
    auto readerFn = [&]()
    {
        while (!done.load(std::memory_order_acquire))
        {
            auto ops = schedule.GetAllOperations();
            EXPECT_GE(ops.size(), 1U);
            EXPECT_EQ(schedule.GetOperationByName("TestConcurrentOp1"), &op1);
            std::unique_ptr<Kernel> k1(schedule.GetKernelInstance("TestConcurrentKernel1"));
            EXPECT_NE(k1, nullptr);
        }
    };

    std::thread reader1(readerFn);
    std::thread reader2(readerFn);

    schedule.opCreators_.push_back(CreateReloadOp2);
    for (int i = 0; i < 50; ++i)
    {
        schedule.Reload();
    }
    done.store(true, std::memory_order_release);
    reader1.join();
    reader2.join();

    EXPECT_EQ(schedule.GetAllOperations().size(), 2U);
    EXPECT_EQ(schedule.GetOperationByName("TestConcurrentOp2"), &op2);
    std::unique_ptr<Kernel> k2(schedule.GetKernelInstance("TestConcurrentKernel2"));
    ASSERT_NE(k2, nullptr);
    EXPECT_EQ(k2->GetName(), "TestConcurrentKernel2");
}
}  // namespace Mki
