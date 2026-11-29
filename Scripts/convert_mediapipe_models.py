#!/usr/bin/env python3
"""Convert the two pinned MediaPipe models from their float16 TFLite format.

This exporter handles only the operators and fixed tensor layouts used by
these models. Compare converted outputs with a TFLite interpreter when changing
the upstream files.
"""

import argparse
import hashlib
from pathlib import Path

import numpy as np
import onnx
from onnx import TensorProto, helper, numpy_helper
import tflite


def convert(source, destination, output_names):
    model = tflite.Model.GetRootAsModel(source.read_bytes(), 0)
    graph = model.Subgraphs(0)
    nodes, initializers, constants = [], {}, {}
    dtypes = {
        tflite.TensorType.FLOAT32: np.dtype("<f4"),
        tflite.TensorType.FLOAT16: np.dtype("<f2"),
        tflite.TensorType.INT32: np.dtype("<i4"),
    }

    def shape(index):
        return tuple(int(x) for x in graph.Tensors(int(index)).ShapeAsNumpy())

    def name(index):
        index = int(index)
        if index in constants and f"t{index}" not in initializers:
            constant(f"t{index}", constants[index])
        return f"t{index}"

    def constant(key, value):
        initializers[key] = numpy_helper.from_array(np.asarray(value), key)
        return key

    for index in range(graph.TensorsLength()):
        tensor = graph.Tensors(index)
        buf = model.Buffers(tensor.Buffer())
        if buf.DataLength():
            constants[index] = np.frombuffer(buf.DataAsNumpy(), dtypes[tensor.Type()]).reshape(shape(index))

    def operation(kind, ins, outs, **kwargs):
        nodes.append(helper.make_node(kind, ins, outs, **kwargs))

    def activation(fused, data, out):
        activations = {
            tflite.ActivationFunctionType.NONE: "Identity",
            tflite.ActivationFunctionType.RELU: "Relu",
        }
        operation(activations[fused], [data], [out])

    def options(op, cls):
        table = op.BuiltinOptions()
        result = cls()
        result.Init(table.Bytes, table.Pos)
        return result

    builtins = tflite.BuiltinOperator
    inputs = list(graph.InputsAsNumpy())
    for n in range(graph.OperatorsLength()):
        op = graph.Operators(n)
        kind = model.OperatorCodes(op.OpcodeIndex()).BuiltinCode()
        ins, outs = list(op.InputsAsNumpy()), list(op.OutputsAsNumpy())
        out, prefix = name(outs[0]), f"n{n}"
        if kind == builtins.DEQUANTIZE:
            weight = constants[ins[0]]
            assert weight.dtype == np.float16
            constants[outs[0]] = weight.astype(np.float32)
            continue
        if kind in (builtins.CONV_2D, builtins.DEPTHWISE_CONV_2D, builtins.MAX_POOL_2D):
            image = prefix + "_nchw"
            transformed = prefix + "_result"
            reversed_layout = prefix + "_nhwc"
            operation("Transpose", [name(ins[0])], [image], perm=[0, 3, 1, 2])
            if kind == builtins.MAX_POOL_2D:
                opt = options(op, tflite.Pool2DOptions)
                attrs = {"kernel_shape": [opt.FilterHeight(), opt.FilterWidth()]}
                layer_inputs, layer = [image], "MaxPool"
            else:
                depthwise = kind == builtins.DEPTHWISE_CONV_2D
                opt = options(op, tflite.DepthwiseConv2DOptions if depthwise else tflite.Conv2DOptions)
                weights = constants[ins[1]]
                weights = weights.transpose(3, 0, 1, 2) if depthwise else weights.transpose(0, 3, 1, 2)
                attrs = {
                    "group": shape(ins[0])[3] if depthwise else 1,
                    "dilations": [opt.DilationHFactor(), opt.DilationWFactor()],
                }
                layer_inputs = [image, constant(prefix + "_weights", weights), name(ins[2])]
                layer = "Conv"
            attrs.update(
                strides=[opt.StrideH(), opt.StrideW()],
                auto_pad="SAME_UPPER" if opt.Padding() == tflite.Padding.SAME else "VALID",
            )
            operation(layer, layer_inputs, [transformed], **attrs)
            operation("Transpose", [transformed], [reversed_layout], perm=[0, 2, 3, 1])
            activation(opt.FusedActivationFunction(), reversed_layout, out)
        elif kind == builtins.PRELU:
            operation("PRelu", [name(i) for i in ins], [out])
        elif kind == builtins.ADD:
            operation("Add", [name(i) for i in ins], [prefix])
            activation(options(op, tflite.AddOptions).FusedActivationFunction(), prefix, out)
        elif kind == builtins.RELU:
            operation("Relu", [name(ins[0])], [out])
        elif kind == builtins.PAD:
            pads = constants[ins[1]].T.flatten().astype(np.int64)
            operation("Pad", [name(ins[0]), constant(prefix + "_pads", pads)], [out])
        elif kind == builtins.RESHAPE:
            dims = np.array(shape(outs[0]), dtype=np.int64)
            operation("Reshape", [name(ins[0]), constant(prefix + "_shape", dims)], [out])
        elif kind == builtins.CONCATENATION:
            opt = options(op, tflite.ConcatenationOptions)
            operation("Concat", [name(i) for i in ins], [prefix], axis=opt.Axis())
            activation(opt.FusedActivationFunction(), prefix, out)
        else:
            raise ValueError(f"Unsupported TFLite operator {kind}")

    assert len(inputs) == 1
    outputs = list(graph.OutputsAsNumpy())
    assert len(outputs) == len(output_names)
    values = [helper.make_tensor_value_info(name(inputs[0]), TensorProto.FLOAT, shape(inputs[0]))]
    output_values = []
    for index, key in zip(outputs, output_names, strict=True):
        operation("Identity", [name(index)], [key])
        output_values.append(helper.make_tensor_value_info(key, TensorProto.FLOAT, shape(index)))

    exported = helper.make_model(
        helper.make_graph(nodes, destination.stem, values, output_values, list(initializers.values())),
        producer_name="WAWA PANDA MediaPipe conversion",
        opset_imports=[helper.make_opsetid("", 13)],
        ir_version=8,
    )
    onnx.checker.check_model(exported)
    onnx.save(exported, destination)
    print(destination, hashlib.sha256(destination.read_bytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("detector", type=Path)
    parser.add_argument("landmarks", type=Path)
    parser.add_argument("asset_directory", type=Path)
    args = parser.parse_args()
    args.asset_directory.mkdir(parents=True, exist_ok=True)
    convert(args.detector, args.asset_directory / "FaceDetector.onnx", ["boxes", "scores"])
    convert(args.landmarks, args.asset_directory / "FaceLandmarks.onnx", ["landmarks", "presence"])
