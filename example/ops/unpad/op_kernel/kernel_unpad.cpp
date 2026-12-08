/*
 * Copyright (c) 2024 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "kernel_operator.h"
#include "ops/unpad/tiling/tiling_data.h"
#include "ops/utils/common/kernel/kernel_utils.h"
using namespace AscendC;

constexpr int32_t BUFFER_NUM = 1;
constexpr int32_t ELE_PER_BLK = 8;
constexpr int32_t MAX_BATCH_NUM = 64;

class KernelUnpad
{
   public:
    __aicore__ inline KernelUnpad() {}
    __aicore__ inline void Init(GM_ADDR input_ids, GM_ADDR cum_offsets_now, GM_ADDR token_num, GM_ADDR seq_len,
                                GM_ADDR x_remove_padding, GM_ADDR cum_offsets_out, GM_ADDR padding_offset,
                                uint32_t padLength_, uint32_t batch)
    {
        this->padLength_ = padLength_;
        this->batch_ = batch;
        inputIdsGm.SetGlobalBuffer((__gm__ int64_t *)input_ids, padLength_ * batch_);
        cumOffsetsNowGm.SetGlobalBuffer((__gm__ int32_t *)cum_offsets_now, batch_);
        tokenNumGm.SetGlobalBuffer((__gm__ int64_t *)token_num, 1);
        seqLenGm.SetGlobalBuffer((__gm__ int32_t *)seq_len, batch_);
        xRemovePaddingGm.SetGlobalBuffer((__gm__ int64_t *)x_remove_padding, padLength_ * batch_);
        cumOffsetOutGm.SetGlobalBuffer((__gm__ int32_t *)cum_offsets_out, batch_);
        paddingOffsetGm.SetGlobalBuffer((__gm__ int32_t *)padding_offset, padLength_ * batch_);
        padLengthAlign_ = ((padLength_ + ELE_PER_BLK - 1) / ELE_PER_BLK) * ELE_PER_BLK;
        pipe_.InitBuffer(inputIdsQueue_, BUFFER_NUM, padLengthAlign_ * sizeof(int64_t));
        pipe_.InitBuffer(cumOffsetsQueue_, BUFFER_NUM, MAX_BATCH_NUM * sizeof(int32_t));
        pipe_.InitBuffer(seqLenQueue_, BUFFER_NUM, MAX_BATCH_NUM * sizeof(int32_t));
        pipe_.InitBuffer(xRemovePaddingQueue_, padLengthAlign_ * sizeof(int64_t));
        pipe_.InitBuffer(cumOffsetOutQueue_, BUFFER_NUM, MAX_BATCH_NUM * sizeof(int32_t));
        pipe_.InitBuffer(broadCastBuf_, padLengthAlign_ * sizeof(int32_t));
        pipe_.InitBuffer(cumOffsetsBuf_, MAX_BATCH_NUM * sizeof(int32_t));
        pipe_.InitBuffer(seqLenBuf_, MAX_BATCH_NUM * sizeof(int32_t));
    }

    __aicore__ inline void Process()
    {
        AscendC::PipeBarrier<PIPE_MTE2>();
        AscendC::PipeBarrier<PIPE_ALL>();
        for (uint64_t i = 0; i < batch_; i++)
        {
            CopyIn(i);
            CopyOnce();
            AscendC::PipeBarrier<PIPE_MTE2>();
            ComputeOnce(i);
            ComputeRemovePadding();
            AscendC::PipeBarrier<PIPE_V>();
            CopyOut(i);
            CopyOutOnce(i);
        }
        ClearStep();
    }

   private:
    // 本次搬运长度不超过 Tensor 里剩下的元素，避免越过 batch_ * padLength_。
    __aicore__ inline uint32_t Clip(int64_t offset, uint32_t request) const
    {
        const int64_t limit = static_cast<int64_t>(batch_) * padLength_;
        if (offset < 0 || offset >= limit)
        {
            return 0;
        }
        const int64_t remain = limit - offset;
        return static_cast<uint32_t>(request < remain ? request : remain);
    }

    // 910B 支持 DataCopyPad：按真实字节数搬，GM 起点不必 32B 对齐，UB 侧补齐。
    // 310P 不支持，整段标量，避免标量回写和 DataCopy 混用同一条 64B cache line。
#if defined(__CCE_KT_TEST__) || (__CCE_AICORE__ == 220)
    template <typename T>
    __aicore__ inline void CopyGm(LocalTensor<T> dst, GlobalTensor<T> src, uint32_t count)
    {
        const uint32_t perBlk = 32 / sizeof(T);
        const uint32_t tail = count % perBlk;
        const uint8_t rightPad = static_cast<uint8_t>(tail == 0 ? 0 : perBlk - tail);
        DataCopyExtParams ext{1, static_cast<uint32_t>(count * sizeof(T)), 0, 0, 0};
        DataCopyPadExtParams<T> pad{rightPad != 0, 0, rightPad, static_cast<T>(0)};
        DataCopyPad(dst, src, ext, pad);
    }

    template <typename T>
    __aicore__ inline void CopyGm(GlobalTensor<T> dst, LocalTensor<T> src, uint32_t count)
    {
        DataCopyExtParams ext{1, static_cast<uint32_t>(count * sizeof(T)), 0, 0, 0};
        DataCopyPad(dst, src, ext);
    }
#else
    // 310P 分支：标量搬运。SetValue 写 GM 走标量管道(S)，与 MTE3 的 DataCopy 存在
    // 同一条 cache line 的读写竞争，进出都要用 PIPE_ALL 隔开。
    template <typename T>
    __aicore__ inline void CopyGm(LocalTensor<T> dst, GlobalTensor<T> src, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i)
        {
            dst.SetValue(i, src.GetValue(i));
        }
    }

    template <typename T>
    __aicore__ inline void CopyGm(GlobalTensor<T> dst, LocalTensor<T> src, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i)
        {
            dst.SetValue(i, src.GetValue(i));
        }
    }
#endif

    // 末尾补 0：从 tailIndex 一直清到 Tensor 结尾。单次最多搬 padLengthAlign_ 个，
    // 因为 UB 里只准备了这么多 0，所以按块循环。
    template <typename T>
    __aicore__ inline void ZeroTail(GlobalTensor<T> gm, LocalTensor<T> zeroBuf, int64_t tailIndex, int32_t cumLast)
    {
        if (cumLast <= 0)
        {
            return;
        }
        int64_t offset = tailIndex;
        int64_t remain = cumLast;
        while (remain > 0)
        {
            const uint32_t count = Clip(offset, padLengthAlign_);
            if (count == 0)
            {
                break;
            }
            CopyGm(gm[offset], zeroBuf, count);
            offset += count;
            remain -= count;
        }
    }

    __aicore__ inline void CopyOnce()
    {
        LocalTensor<int32_t> seqLenLocal = seqLenQueue_.AllocTensor<int32_t>();
        AscendC::LocalTensor<int32_t> cumOffsetsBuffer = cumOffsetsBuf_.Get<int32_t>();
        AscendC::LocalTensor<int32_t> seqLenBufBuffer = seqLenBuf_.Get<int32_t>();
        const uint32_t batch = static_cast<uint32_t>(batch_);
        CopyGm(seqLenLocal, seqLenGm, batch);
        CopyGm(cumOffsetsBuffer, cumOffsetsNowGm, batch);
        CopyGm(seqLenBufBuffer, seqLenGm, batch);
        seqLenQueue_.EnQue(seqLenLocal);
    }

    __aicore__ inline void ComputeOnce(uint32_t progress)
    {
        AscendC::LocalTensor<int32_t> cumOffsetsBuffer = cumOffsetsBuf_.Get<int32_t>();
        LocalTensor<int32_t> seqLenLocal = seqLenQueue_.DeQue<int32_t>();
        AscendC::LocalTensor<int32_t> broadCast = broadCastBuf_.Get<int32_t>();
        AscendC::LocalTensor<int32_t> cumOffsetOutLocal = cumOffsetOutQueue_.AllocTensor<int32_t>();
        seqLenZero_ = seqLenLocal.GetValue(0);
        if (progress == 0)
        {
            Duplicate(broadCast, (int32_t)0, padLengthAlign_);
            AscendC::PipeBarrier<PIPE_ALL>();
        }
        else
        {
            Duplicate(broadCast, (int32_t)cumOffsetsBuffer.GetValue(progress - 1), padLengthAlign_);
            AscendC::PipeBarrier<PIPE_V>();
        }
        AscendC::PipeBarrier<PIPE_ALL>();
        cumOffsetOutLocal.SetValue(0, (int32_t)0);
        for (uint32_t x = 1; x < batch_; x++)
        {
            cumOffsetOutLocal.SetValue(x, cumOffsetsBuffer.GetValue(x - 1));
        }
        cumOffsetOutQueue_.EnQue<int32_t>(cumOffsetOutLocal);
        seqLenQueue_.FreeTensor(seqLenLocal);
    }

    __aicore__ inline void CopyOutOnce(uint64_t progress)
    {
        AscendC::LocalTensor<int32_t> cumOffsetsBuffer = cumOffsetsBuf_.Get<int32_t>();
        LocalTensor<int32_t> cumOffsetOutLocal = cumOffsetOutQueue_.DeQue<int32_t>();
        AscendC::LocalTensor<int32_t> broadCast = broadCastBuf_.Get<int32_t>();
        int64_t outIndex = 0;
        if (progress != 0)
        {
            outIndex = seqLenZero_ + static_cast<int64_t>(progress - 1) * padLength_ -
                       cumOffsetsBuffer.GetValue(progress - 1) + cumOffsetsBuffer.GetValue(0);
        }
        const uint32_t count = Clip(outIndex, padLengthAlign_);
        if (count > 0)
        {
            CopyGm(paddingOffsetGm[outIndex], broadCast, count);
        }
        CopyGm(cumOffsetOutGm, cumOffsetOutLocal, static_cast<uint32_t>(batch_));
        cumOffsetOutQueue_.FreeTensor(cumOffsetOutLocal);
    }

    __aicore__ inline void CopyIn(uint64_t progress)
    {
        LocalTensor<int64_t> inputIdsLocal = inputIdsQueue_.AllocTensor<int64_t>();
        const int64_t inIndex = static_cast<int64_t>(progress) * padLength_;
        const uint32_t count = Clip(inIndex, padLengthAlign_);
        CopyGm(inputIdsLocal, inputIdsGm[inIndex], count);
#if !defined(__CCE_KT_TEST__) && (__CCE_AICORE__ != 220)
        // 310P 走标量搬运，UB 里没读到的部分要显式清零。
        for (uint32_t i = count; i < padLengthAlign_; ++i)
        {
            inputIdsLocal.SetValue(i, (int64_t)0);
        }
#endif
        inputIdsQueue_.EnQue(inputIdsLocal);
    }

    __aicore__ inline void ComputeRemovePadding()
    {
        LocalTensor<int64_t> inputIdsLocal = inputIdsQueue_.DeQue<int64_t>();
        AscendC::LocalTensor<int32_t> broadCast = broadCastBuf_.Get<int32_t>();
        AscendC::LocalTensor<int64_t> xRemovePaddingLocal = xRemovePaddingQueue_.Get<int64_t>();
        DataCopy(xRemovePaddingLocal, inputIdsLocal, padLengthAlign_);
        AscendC::PipeBarrier<PIPE_ALL>();
        inputIdsQueue_.FreeTensor(inputIdsLocal);
    }
    __aicore__ inline void CopyOut(uint64_t progress)
    {
        AscendC::LocalTensor<int32_t> cumOffsetsBuffer = cumOffsetsBuf_.Get<int32_t>();
        AscendC::LocalTensor<int32_t> seqLenBufBuffer = seqLenBuf_.Get<int32_t>();
        LocalTensor<int64_t> xRemovePaddingLocal = xRemovePaddingQueue_.Get<int64_t>();
        AscendC::LocalTensor<int32_t> broadCast = broadCastBuf_.Get<int32_t>();

        int64_t outIndex = 0;
        if (progress != 0)
        {
            outIndex = static_cast<int64_t>(progress) * padLength_ - cumOffsetsBuffer.GetValue(progress - 1);
        }
        const uint32_t count = Clip(outIndex, padLengthAlign_);
        if (count > 0)
        {
            CopyGm(xRemovePaddingGm[outIndex], xRemovePaddingLocal, count);
        }
        AscendC::PipeBarrier<PIPE_ALL>();
    }

    __aicore__ inline void ClearStep()
    {
        AscendC::LocalTensor<int32_t> cumOffsetsBuffer = cumOffsetsBuf_.Get<int32_t>();
        LocalTensor<int64_t> xRemovePaddingLocal = xRemovePaddingQueue_.Get<int64_t>();
        AscendC::LocalTensor<int32_t> broadCast = broadCastBuf_.Get<int32_t>();
        AscendC::PipeBarrier<PIPE_ALL>();

        for (int32_t i = 0; i < padLengthAlign_; i++)
        {
            xRemovePaddingLocal.SetValue(i, (int64_t)0);
        }
        Duplicate(broadCast, (int32_t)0, padLengthAlign_);
        AscendC::PipeBarrier<PIPE_ALL>();

        const int32_t cumLast = cumOffsetsBuffer.GetValue(batch_ - 1);
        const int64_t tailIndex = static_cast<int64_t>(batch_ * padLength_) - cumLast;
        ZeroTail(paddingOffsetGm, broadCast, tailIndex, cumLast);
        ZeroTail(xRemovePaddingGm, xRemovePaddingLocal, tailIndex, cumLast);
    }

   private:
    TPipe pipe_;
    TQue<QuePosition::VECIN, BUFFER_NUM> inputIdsQueue_, cumOffsetsQueue_, tokenNumQueue_, seqLenQueue_;
    TQue<QuePosition::VECOUT, BUFFER_NUM> cumOffsetOutQueue_, paddingOffsetQueue_;
    AscendC::TBuf<AscendC::TPosition::VECCALC> broadCastBuf_;
    AscendC::TBuf<AscendC::TPosition::VECCALC> cumOffsetsBuf_;
    AscendC::TBuf<AscendC::TPosition::VECCALC> seqLenBuf_;
    AscendC::TBuf<AscendC::TPosition::VECCALC> xRemovePaddingQueue_;

    GlobalTensor<int32_t> cumOffsetsNowGm, seqLenGm, cumOffsetOutGm, paddingOffsetGm;
    GlobalTensor<int64_t> inputIdsGm, tokenNumGm, xRemovePaddingGm;
    uint32_t padLength_{1};
    uint64_t batch_{1};
    uint32_t padLengthAlign_{16};
    int64_t seqLenZero_{0};
};

inline __aicore__ void InitTilingData(const __gm__ uint8_t *p_tilingdata, Mki::UnpadTilingData *tilingdata)
{
#if defined(__CCE_KT_TEST__) || (__CCE_AICORE__ == 220)
    tilingdata->padLength = (*(const __gm__ uint32_t *)(p_tilingdata + 0));
    tilingdata->batch = (*(const __gm__ uint32_t *)(p_tilingdata + 4));

#else
    AscendC::TPipe pipe;
    __ubuf__ uint8_t *tilingdata_in_ub = nullptr;
    CopyGmTilingToUb(tilingdata_in_ub, p_tilingdata, sizeof(Mki::UnpadTilingData), &pipe);
    AscendC::PipeBarrier<PIPE_ALL>();
    tilingdata->padLength = (*(__ubuf__ uint32_t *)(tilingdata_in_ub + 0));
    tilingdata->batch = (*(__ubuf__ uint32_t *)(tilingdata_in_ub + 4));
    AscendC::PipeBarrier<PIPE_ALL>();
#endif
}

#define GET_TILING_DATA(tiling_data, tiling_arg) \
    Mki::UnpadTilingData tiling_data;            \
    InitTilingData(tiling_arg, &(tiling_data))

extern "C" __global__ __aicore__ void unpad(GM_ADDR input_ids, GM_ADDR cum_offsets_now, GM_ADDR token_num,
                                            GM_ADDR seq_len, GM_ADDR x_remove_padding, GM_ADDR cum_offsets_out,
                                            GM_ADDR padding_offset, GM_ADDR workspace, GM_ADDR tiling)
{
    GET_TILING_DATA(tilingData, tiling);
    KernelUnpad op;
    op.Init(input_ids, cum_offsets_now, token_num, seq_len, x_remove_padding, cum_offsets_out, padding_offset,
            tilingData.padLength, tilingData.batch);
    op.Process();
}
