#!/usr/bin/env python3
"""把 DocAligner ONNX 中的 Einsum 加权和改写为等价 Mul/Add，便于 onnx2ncnn 转换。

DocAligner lcnet100 的 BiFPN 使用 Einsum("i,i...->...") 做可学习加权求和，
ncnn 的 onnx2ncnn 不识别 Einsum；权重分支只有常量（ReLU/ReduceSum/Add/Div），
因此直接离线折叠为常量标量，再把加权和展开成 Mul + Add。

用法：
    python3 rewrite_onnx.py <docaligner_lcnet100.onnx> <docaligner_ncnn.onnx>
依赖：onnx、numpy
"""
import argparse
from collections import Counter

import numpy as np
import onnx
from onnx import helper, numpy_helper

EPS = 1e-4


def find_initializer(name, producers, inits, seen=None):
    """沿着输入链向上找一个 initializer 名称（权重分支是纯常量表达式）。"""
    if name in inits:
        return name
    if seen is None:
        seen = set()
    if name in seen:
        return None
    seen.add(name)
    node = producers.get(name)
    if node is None:
        return None
    for inp in node.input:
        if not inp:
            continue
        found = find_initializer(inp, producers, inits, seen)
        if found:
            return found
    return None


def rewrite(src_path, dst_path):
    model = onnx.load(src_path)
    graph = model.graph
    inits = {i.name: numpy_helper.to_array(i) for i in graph.initializer}
    producers = {o: n for n in graph.node for o in n.output}

    removed_outputs = set()
    replacements = {}  # id(Einsum node) -> replacement nodes
    extra_inits = []
    count = 0

    for node in graph.node:
        if node.op_type != "Einsum":
            continue
        eq = [a.s for a in node.attribute if a.name == "equation"][0]
        if isinstance(eq, bytes):
            eq = eq.decode()
        if eq != "i,i...->...":
            raise ValueError("unsupported Einsum equation: %s" % eq)

        # 1) 折叠权重：w = relu(W) / (sum(relu(W)) + eps)
        weight_name = find_initializer(node.input[0], producers, inits)
        if weight_name is None:
            raise ValueError("cannot locate weights initializer for %s" % node.output[0])
        w = np.maximum(inits[weight_name], 0.0)
        w = (w / (w.sum() + EPS)).astype(np.float32)

        # 2) Concat(Unsqueeze(x_j, 0)) 的每个 x_j 乘标量权重后相加
        concat = producers.get(node.input[1])
        if concat is None or concat.op_type != "Concat":
            raise ValueError("unsupported weighted-sum input for %s" % node.output[0])
        seq = []
        terms = []
        for j, concat_in in enumerate(concat.input):
            un = producers.get(concat_in)
            if un is None or un.op_type != "Unsqueeze":
                raise ValueError("unexpected Concat input %s" % concat_in)
            x = un.input[0]
            cname = "__ws_w%d_%d" % (count, j)
            extra_inits.append(
                numpy_helper.from_array(
                    np.array([w[j]], dtype=np.float32).reshape(1, 1, 1, 1), name=cname
                )
            )
            mul_out = "__ws_mul%d_%d" % (count, j)
            seq.append(helper.make_node("Mul", [x, cname], [mul_out]))
            terms.append(mul_out)
            removed_outputs.add(concat_in)

        acc = terms[0]
        for k, term in enumerate(terms[1:]):
            add_out = "__ws_add%d_%d" % (count, k)
            seq.append(helper.make_node("Add", [acc, term], [add_out]))
            acc = add_out
        seq[-1].output[0] = node.output[0]
        replacements[id(node)] = seq
        removed_outputs.add(node.input[1])
        removed_outputs.add(node.output[0])

        # 权重归一化分支（Relu/ReduceSum/Add/Div/Constant）只服务于该 Einsum
        stack = [node.input[0]]
        while stack:
            name = stack.pop()
            if name in removed_outputs:
                continue
            sub = producers.get(name)
            if sub is None:
                continue
            removed_outputs.add(name)
            stack.extend(i for i in sub.input if i)
        count += 1

    if count == 0:
        raise ValueError("no Einsum nodes found; model may already be rewritten")

    new_nodes = []
    for node in graph.node:
        if id(node) in replacements:
            new_nodes.extend(replacements[id(node)])
        elif node.op_type != "Einsum":
            new_nodes.append(node)

    # 死代码消除：从图输出反向标记存活节点，去掉旧 Einsum 权重分支、Unsqueeze/Concat 等
    live = {o.name for o in graph.output}
    kept = []
    for node in reversed(new_nodes):
        if any(o in live for o in node.output):
            kept.append(node)
            live.update(i for i in node.input if i)
    kept.reverse()
    new_nodes = kept

    del graph.node[:]
    graph.node.extend(new_nodes)
    for tensor in extra_inits:
        graph.initializer.append(tensor)

    # 清理未被引用的 initializer
    used_inputs = live
    kept_inits = [i for i in graph.initializer if i.name in used_inputs]
    del graph.initializer[:]
    graph.initializer.extend(kept_inits)

    out_model = helper.make_model(graph, opset_imports=[helper.make_opsetid("", 16)])
    out_model.ir_version = 8
    onnx.checker.check_model(out_model)
    onnx.save(out_model, dst_path)
    print("rewrote %d Einsum nodes -> %s" % (count, dst_path))
    print("ops:", dict(Counter(n.op_type for n in graph.node)))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("src", help="input DocAligner ONNX")
    ap.add_argument("dst", help="output ONNX for onnx2ncnn")
    args = ap.parse_args()
    rewrite(args.src, args.dst)
