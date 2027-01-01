#!/usr/bin/env python3
"""将 MI-GAN 512 migan.onnx 简化为固定 512x512、float32 输入的 ONNX，便于 pnnx 转 ncnn。

用法：python3 prepare_onnx.py migan.onnx migan_f32.onnx

原始 ONNX 输入输出为 uint8，首尾含动态 Shape/Slice/Concat/Resize/Cast；
程序内固定按 512x512 推理，首尾三个 Resize 为恒等操作，因此绕开它们与
uint8 Cast/Round，由 C++ 侧负责 512x512 缩放、整数量化与输出 clamp。
"""
import sys
import onnx
from onnx import helper, TensorProto


def main(src: str, dst: str) -> None:
    m = onnx.load(src)
    g = m.graph
    assert len(g.input) == 2 and len(g.output) == 1, "unexpected MI-GAN graph signature"

    for io in list(g.input) + list(g.output):
        io.type.tensor_type.elem_type = TensorProto.FLOAT
    for io in list(g.input) + list(g.output):
        dims = io.type.tensor_type.shape.dim
        dims[0].dim_value = 1
        dims[2].dim_value = 512
        dims[3].dim_value = 512

    # 首尾 3 个 Resize（索引 9/21/696）均是 512x512 恒等映射，其余为网络内部上采样，必须保留
    outer_resize = {g.node[i].output[0] for i in (9, 21, 696)
                    if g.node[i].op_type == "Resize"}
    rewire = {}
    for n in g.node:
        if n.op_type in ("Cast", "Round") or (
            n.op_type == "Resize" and n.output[0] in outer_resize
        ):
            rewire[n.output[0]] = n.input[0]

    def resolve(x: str) -> str:
        seen = set()
        while x in rewire and x not in seen:
            seen.add(x)
            x = rewire[x]
        return x

    producers = {out: n for n in g.node for out in n.output}
    needed = set()
    queue = [o.name for o in g.output]
    while queue:
        name = queue.pop()
        n = producers.get(name)
        if n is None or n.name in needed:
            continue
        needed.add(n.name)
        for inp in n.input:
            src_name = resolve(inp)
            if src_name in producers:
                queue.append(src_name)

    kept = []
    for n in g.node:
        if n.name not in needed:
            continue
        n.input[:] = [resolve(x) for x in n.input]
        kept.append(n)

    ng = helper.make_graph(kept, "migan_f32", g.input, g.output, initializer=g.initializer)
    nm = helper.make_model(ng, opset_imports=m.opset_import, producer_name="migan-f32-simplified")
    onnx.checker.check_model(nm)
    onnx.save(nm, dst)
    print(f"kept {len(kept)} nodes -> {dst}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: prepare_onnx.py <migan.onnx> <migan_f32.onnx>")
    main(sys.argv[1], sys.argv[2])
