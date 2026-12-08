#
# Copyright (c) 2024 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See the License for the specific language governing permissions and limitations under the License.
#
"""Unpad 覆盖性用例。

与 test_unpad.py 的差异：本文件用 -9999 作输出初值，并对**整块输出 Tensor 逐元素**校验，
而不只比对前 token_num 个有效 token。这样「漏写」「被旧数据覆盖」「padding 区未清零」
三类问题都会暴露；test_unpad.py 只覆盖有效 token，测不到这些。

覆盖维度：
  batch    : 1、2、4、7、8、12、16、64（含 <8、==8、>8、==MAX_BATCH_NUM 四档）
  padLength: 1、8、9、16、17、33、128（含 <8、==8、非 8 倍数、远大于 padLengthAlign 四种）
  seq_len  : 全满、全 0、交替 0、首行 0、末行 0、单 token、随机
"""

import os
import sys
import unittest

import numpy as np
import torch

sys.path.append(f"{os.environ['MKI_HOME_PATH']}/tests/pythontest")
import op_test

OP_NAME = "UnpadOperation"
OP_PARAM0 = {}

# 输出初值。任何未被写入或被旧数据覆盖的元素都会与正确结果（0 或 token）不等。
SENTINEL = -9999


def build_golden(input_ids, cum_offsets_now, seq_len, batch, padlen):
    """按算子的定义计算三块输出的期望值（逐元素，含 padding 区）。"""
    token_num = int(seq_len.sum())

    xrp = np.zeros(0, dtype=np.int64)
    for i in range(batch):
        xrp = np.concatenate((xrp, input_ids[i][0 : seq_len[i]]))

    cum_out = np.zeros(batch, dtype=np.int32)
    for i in range(1, batch):
        cum_out[i] = cum_offsets_now[i - 1]

    po = np.zeros(0, dtype=np.int32)
    for i in range(batch):
        if i == 0:
            po = np.concatenate((po, np.zeros(seq_len[0], dtype=np.int32)))
        elif seq_len[i] > 0:
            po = np.concatenate((po, np.full(seq_len[i], cum_offsets_now[i - 1], dtype=np.int32)))

    total = batch * padlen
    xrp = np.pad(xrp, (0, total - token_num))
    po = np.pad(po, (0, total - token_num))
    return xrp, cum_out, po


class TestUnpadCoverage(op_test.OpTest):
    def _run(self, batch, padlen, seq_len, seed=0):
        seq_len = np.array(seq_len, dtype=np.int64)
        zeros_num = np.array(batch * [padlen]) - seq_len
        cum_offsets_now = np.cumsum(zeros_num)
        token_num = int(seq_len.sum())

        input_ids = np.zeros((batch, padlen), dtype=np.int64)
        for r in range(batch):
            if seq_len[r] > 0:
                # 可精确比较的递增值，row 之间错开，能定位到具体哪一行被覆盖。
                input_ids[r][0 : seq_len[r]] = np.arange(1, seq_len[r] + 1) + r * 100

        g_xrp, g_cum, g_po = build_golden(input_ids, cum_offsets_now, seq_len, batch, padlen)
        total = batch * padlen

        self.set_param(OP_NAME, OP_PARAM0)
        outs = self.execute_perf(
            [
                torch.from_numpy(input_ids.copy()),
                torch.from_numpy(cum_offsets_now.reshape(batch, 1).astype(np.int32)),
                torch.from_numpy(np.array([[token_num]], dtype=np.int64)),
                torch.from_numpy(seq_len.reshape(batch, 1).astype(np.int32)),
            ],
            [
                torch.full((1, total), SENTINEL, dtype=torch.int64),
                torch.full((batch, 1), SENTINEL, dtype=torch.int32),
                torch.full((1, total), SENTINEL, dtype=torch.int32),
            ],
        )
        if outs is None:
            self.skipTest("current SoC not supported")

        got_xrp = outs[0].numpy().reshape(-1)
        got_cum = outs[1].numpy().reshape(-1)
        got_po = outs[2].numpy().reshape(-1)

        ctx = f"batch={batch} padlen={padlen} seq_len={seq_len.tolist()}"

        # 逐元素比对整块输出，不用 allclose，避免个别元素被覆盖时漏检。
        for i in range(total):
            self.assertEqual(got_xrp[i], g_xrp[i], f"{ctx} x_remove_padding[{i}]")
        for i in range(total):
            self.assertEqual(got_po[i], g_po[i], f"{ctx} padding_offset[{i}]")
        for i in range(batch):
            self.assertEqual(got_cum[i], g_cum[i], f"{ctx} cum_offsets_out[{i}]")
        return outs

    # ---------------- 回归：原有 test_unpad.py 的场景 ----------------
    def test_legacy_batch4_pad9(self):
        """原测试场景，保留以保证旧功能不回退。"""
        self._run(4, 9, [6, 0, 8, 6], seed=179)

    # ---------------- batch 维度 ----------------
    def test_batch_below_blk(self):
        """batch < 8：cum_offsets_out 不足一个 32B 块，整段标量/补齐路径。"""
        for batch in (1, 2, 7):
            with self.subTest(batch=batch):
                self._run(batch, 9, [9] * batch, seed=batch)

    def test_batch_equal_blk(self):
        """batch == 8：cum_offsets_out 恰好一个 32B 块。"""
        self._run(8, 9, [9] * 8, seed=8)

    def test_batch_above_blk(self):
        """batch 在 9..15：cum_offsets_out 出现「对齐前缀 + 尾块」的形状。"""
        for batch in (9, 12, 15):
            with self.subTest(batch=batch):
                self._run(batch, 9, [9] * batch, seed=batch)

    def test_batch_max(self):
        """batch == 64 == MAX_BATCH_NUM：上界。旧代码固定搬 64 个，正好不越界。"""
        self._run(64, 9, [9] * 64, seed=64)

    # ---------------- padLength 维度 ----------------
    def test_padlen_below_blk(self):
        """padLength < 8：padLengthAlign_ 被抬到 8，GM 实际长度更短。"""
        self._run(4, 1, [1, 0, 1, 0], seed=101)

    def test_padlen_equal_blk(self):
        """padLength == 8：padLengthAlign_ 与真实长度相同，不产生越界。"""
        self._run(4, 8, [8] * 4, seed=108)

    def test_padlen_not_multiple(self):
        """padLength 非 8 的倍数：最后一行起点不对齐 32B。"""
        for padlen in (9, 17, 33):
            with self.subTest(padlen=padlen):
                self._run(4, padlen, [padlen, 0, padlen, 0], seed=padlen)

    def test_padlen_large(self):
        """padLength 远大于 padLengthAlign_ 的容量：尾段补零需要多块循环。"""
        self._run(64, 128, [128] * 64, seed=128)

    # ---------------- seq_len 边界 ----------------
    def test_seq_len_all_zero(self):
        """全 0：token_num=0，整块输出都应是 padding 区。"""
        self._run(4, 9, [0, 0, 0, 0], seed=200)

    def test_seq_len_first_zero(self):
        """首行为 0：seqLenZero_ 为 0，CopyOutOnce 的 outIndex 计算走 0 分支。"""
        self._run(4, 9, [0, 9, 9, 9], seed=201)

    def test_seq_len_last_zero(self):
        """末行为 0：cumLast 最大，尾段补零最长。"""
        self._run(4, 9, [9, 9, 9, 0], seed=202)

    def test_seq_len_single_token(self):
        """每行只有 1 个 token：padding 区最大，补零覆盖整个 Tensor 的后段。"""
        self._run(4, 9, [1, 1, 1, 1], seed=203)

    def test_seq_len_total_zero_tokens(self):
        """只有一行全 0、其余满：混合形状。"""
        self._run(7, 33, [33, 2, 0, 5, 33, 1, 0], seed=204)

    def test_random_shapes(self):
        """随机组合，覆盖不规则落点。"""
        cases = [
            (4, 9, [6, 5, 4, 0]),
            (4, 9, [4, 4, 0, 5]),
            (4, 9, [6, 6, 8, 0]),
            (12, 9, [9, 0, 3, 9, 1, 0, 7, 9, 2, 0, 9, 4]),
            (16, 17, [17, 0, 1, 16, 0, 17, 5, 0, 17, 2, 0, 17, 17, 1, 0, 17]),
            (64, 9, [(i * 7) % 10 for i in range(64)]),
        ]
        for batch, padlen, sl in cases:
            with self.subTest(batch=batch, padlen=padlen):
                self._run(batch, padlen, sl, seed=batch * 1000 + padlen)


if __name__ == "__main__":
    unittest.main(verbosity=2)
