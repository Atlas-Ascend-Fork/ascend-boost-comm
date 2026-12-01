#
# Copyright (c) 2024 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
#
import os
import unittest
import numpy as np
import torch
import sys
import logging

sys.path.append(f"{os.environ['MKI_HOME_PATH']}/tests/pythontest")
import op_test


OP_NAME = "UnpadOperation"
OP_PARAM0 = {}

batch = 4
total_length_imm = 9
shape = (batch, total_length_imm)
input_ids = np.zeros(shape)
seq_len = np.random.randint(total_length_imm // 2, total_length_imm, size=shape[0])
seq_len[np.random.randint(1, batch, size=1)] = 0

logging.info("seq_len is %s", seq_len)
for row in range(batch):
    if seq_len[row] == 0:
        input_ids[row][0 : (total_length_imm - 4)] = np.random.randint(1, 2, size=total_length_imm - 4)
    else:
        input_ids[row][0 : seq_len[row]] = np.random.randint(1, 30, size=seq_len[row])

temp_arr = batch * [total_length_imm]
zeros_num = np.array(temp_arr) - np.array(seq_len)
cum_offsets_now = np.cumsum(zeros_num)
token_num = np.sum(seq_len)


class TestUnpad(op_test.OpTest):
    def golden_calc(self, in_tensors):
        g_batch = in_tensors[0].shape[0]
        g_total_length_imm = in_tensors[0].shape[1]
        g_seq_len = in_tensors[3].numpy().flatten()
        g_token_num = in_tensors[2].item()
        g_cum_offsets_now = in_tensors[1].numpy().flatten()
        g_input_ids = in_tensors[0].numpy()

        x_remove_padding = g_input_ids[0][0 : g_seq_len[0]]
        for i in range(1, g_batch):
            if g_seq_len[i] == 0:
                continue
            x_remove_padding = np.concatenate((x_remove_padding, g_input_ids[i][0 : g_seq_len[i]]))

        x_remove_padding = np.pad(x_remove_padding, (0, g_batch * g_total_length_imm - g_token_num))
        cum_offsets_out = np.zeros(g_batch)
        for i in range(1, g_batch):
            cum_offsets_out[i] = g_cum_offsets_now[i - 1]
        padding_offset = g_seq_len[0] * [0]
        for i in range(1, g_batch):
            if g_seq_len[i] == 0:
                continue
            temp_pad_out = np.array(g_seq_len[i] * [g_cum_offsets_now[i - 1]]).reshape(-1)
            padding_offset = np.concatenate((padding_offset, temp_pad_out))
        padding_offset = np.pad(padding_offset, (0, g_batch * g_total_length_imm - g_token_num))
        x_remove_padding = torch.from_numpy(x_remove_padding.reshape(1, g_batch * g_total_length_imm)).long()
        cum_offsets_out = torch.from_numpy(cum_offsets_out.reshape(g_batch, 1)).int()
        padding_offset = torch.from_numpy(padding_offset.reshape(1, g_batch * g_total_length_imm).astype(np.int32))
        return [x_remove_padding, cum_offsets_out, padding_offset]

    def golden_compare(self, out_tensors, golden_out_tensors):
        for i in range(token_num):
            if out_tensors[0][0][i] != golden_out_tensors[0][0][i]:
                return False
            if out_tensors[2][0][i] != golden_out_tensors[2][0][i]:
                return False

        sec_res = torch.allclose(out_tensors[1], golden_out_tensors[1], rtol=0.001, atol=0.001)
        return sec_res

    def test_2d_half(self):
        x_remove_padding_length = batch * total_length_imm
        cum_offsets_out_length = batch

        input_ids1 = np.array(input_ids).astype(np.int64)
        cum_offsets_now1 = np.array(cum_offsets_now).reshape(batch, 1).astype(np.int32)
        token_num1 = np.array(token_num).reshape(1, 1).astype(np.int64)
        seq_len1 = np.array(seq_len).reshape(batch, 1).astype(np.int32)

        self.set_param(OP_NAME, OP_PARAM0)
        self.execute(
            [
                torch.from_numpy(input_ids1),
                torch.from_numpy(cum_offsets_now1),
                torch.from_numpy(token_num1),
                torch.from_numpy(seq_len1),
            ],
            [
                torch.zeros((1, x_remove_padding_length)).long(),
                torch.zeros((cum_offsets_out_length, 1)).int(),
                torch.zeros((1, x_remove_padding_length)).int(),
            ],
        )


if __name__ == '__main__':
    unittest.main()
