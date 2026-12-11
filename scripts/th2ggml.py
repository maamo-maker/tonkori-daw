#!/usr/bin/env python3
"""Converts a Demucs v4 checkpoint (.th, a torch.save zip) to demucs.cpp's ggml file, without torch.

The checkpoint's pickle is read with a restricted unpickler: only the names a tensor needs
(torch._utils._rebuild_tensor_v2, storage types, collections.OrderedDict) are allowed; any
other class is replaced by an inert stand-in, so nothing in the file can run code.
The output layout follows demucs.cpp scripts/convert-pth-to-ggml.py (MIT, Sevag H):
magic (int32), then per tensor: n_dims, name length, dims, name, raw data (squeezed)."""
import sys, zipfile, pickle, struct, collections
import numpy as np

STORAGE = {"HalfStorage": np.float16, "FloatStorage": np.float32, "DoubleStorage": np.float64,
           "LongStorage": np.int64, "IntStorage": np.int32, "BFloat16Storage": None}

class Inert:
    def __init__(self, *a, **k): pass
    def __setstate__(self, s): pass

class StorageType:
    def __init__(self, name): self.name = name

def rebuild_tensor_v2(storage, offset, size, stride, *rest):
    data, dtype = storage
    n = int(np.prod(size)) if len(size) else 1
    itemsize = np.dtype(dtype).itemsize
    # contiguous only (Demucs saves contiguous tensors); checked by the stride
    expect, acc = [], 1
    for d in reversed(size): expect.insert(0, acc); acc *= d
    assert list(stride) == expect or n <= 1, "non-contiguous tensor"
    arr = np.frombuffer(data, dtype=dtype, count=n, offset=offset * itemsize)
    return arr.reshape(size)

class Restricted(pickle.Unpickler):
    def __init__(self, f, z, prefix):
        super().__init__(f); self.z = z; self.prefix = prefix; self.cache = {}
    def find_class(self, module, name):
        if module == "torch._utils" and name == "_rebuild_tensor_v2": return rebuild_tensor_v2
        if module == "torch" and name in STORAGE: return StorageType(name)
        if module == "collections" and name == "OrderedDict": return collections.OrderedDict
        if module == "torch._utils" and name == "_rebuild_parameter":
            return lambda data, requires_grad, hooks: data
        return Inert
    def persistent_load(self, pid):
        kind, stype, key, location, numel = pid
        assert kind == "storage"
        dtype = STORAGE[stype.name]
        if dtype is None: raise ValueError("unsupported storage " + stype.name)
        if key not in self.cache:
            self.cache[key] = self.z.read(self.prefix + "data/" + key)
        return (self.cache[key], dtype)

def load_state(path):
    z = zipfile.ZipFile(path)
    pkl = [n for n in z.namelist() if n.endswith("data.pkl")][0]
    prefix = pkl[: -len("data.pkl")]
    import io
    obj = Restricted(io.BytesIO(z.read(pkl)), z, prefix).load()
    return obj["state"]

def main():
    src, dst, magic = sys.argv[1], sys.argv[2], sys.argv[3]
    state = load_state(src)
    with open(dst, "wb") as f:
        f.write(struct.pack("i", int(magic, 16)))
        for name, t in state.items():
            data = np.ascontiguousarray(np.squeeze(t))
            name_b = name.encode("utf-8")
            f.write(struct.pack("ii", data.ndim, len(name_b)))
            for d in data.shape: f.write(struct.pack("i", d))
            f.write(name_b)
            data.tofile(f)
    print(dst, len(state), "tensors")

if __name__ == "__main__":
    main()
