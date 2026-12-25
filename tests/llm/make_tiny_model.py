#!/usr/bin/env python3
"""A tiny model of random weights, for testing the plumbing where the CI model cannot be downloaded.

    PYTHONPATH=<llama.cpp>/gguf-py make_tiny_model.py <llama.cpp> OUT.gguf

It has a real vocabulary and a real chat template (both from the engine's own source) and knows nothing at all, which
makes it a hard test of one thing: a tool call that is valid with these weights is valid because the engine held it to
the tool's schema.
"""
import sys
import numpy as np
import gguf

src, out = sys.argv[1], sys.argv[2]
vocab = gguf.GGUFReader(src + "/models/ggml-vocab-qwen35.gguf")
template = open(src + "/models/templates/Qwen3.5-4B.jinja", encoding="utf-8").read()


def strings(key):
    f = vocab.fields[key]
    return [bytes(f.parts[i]).decode("utf-8", "replace") for i in f.data]


tokens = strings("tokenizer.ggml.tokens")
merges = strings("tokenizer.ggml.merges")
types = [int(vocab.fields["tokenizer.ggml.token_type"].parts[i][0]) for i in vocab.fields["tokenizer.ggml.token_type"].data]
# the vocabulary file leaves blanks where the family's own marks for tools and thinking are: named here, as in its models
for i, mark in ((151657, "<tool_call>"), (151658, "</tool_call>"), (151665, "<tool_response>"), (151666, "</tool_response>"), (151667, "<think>"), (151668, "</think>")):
    tokens[i], types[i] = mark, 4
n_vocab, n_embd, n_head, n_layer, n_ff, n_ctx = len(tokens), 64, 4, 2, 128, 32768
end = tokens.index("<|im_end|>")

w = gguf.GGUFWriter(out, "qwen2")
w.add_name("tonkori tiny, random")
w.add_block_count(n_layer)
w.add_context_length(n_ctx)
w.add_embedding_length(n_embd)
w.add_feed_forward_length(n_ff)
w.add_head_count(n_head)
w.add_head_count_kv(n_head)
w.add_rope_freq_base(1e6)
w.add_layer_norm_rms_eps(1e-6)
w.add_file_type(gguf.LlamaFileType.MOSTLY_F16)
w.add_tokenizer_model("gpt2")
w.add_tokenizer_pre("qwen35")
w.add_token_list(tokens)
w.add_token_types(types)
w.add_token_merges(merges)
w.add_eos_token_id(end)
w.add_pad_token_id(tokens.index("<|endoftext|>"))
w.add_add_bos_token(False)
w.add_chat_template(template)

rng = np.random.default_rng(7)


def r(*shape, scale=0.05, dtype=np.float16):
    return (rng.standard_normal(shape, dtype=np.float32) * scale).astype(dtype)


w.add_tensor("token_embd.weight", r(n_vocab, n_embd))
w.add_tensor("output_norm.weight", np.ones(n_embd, dtype=np.float32))
for i in range(n_layer):
    b = f"blk.{i}."
    w.add_tensor(b + "attn_norm.weight", np.ones(n_embd, dtype=np.float32))
    w.add_tensor(b + "ffn_norm.weight", np.ones(n_embd, dtype=np.float32))
    for k in ("attn_q", "attn_k", "attn_v"):
        w.add_tensor(b + k + ".weight", r(n_embd, n_embd))
        w.add_tensor(b + k + ".bias", np.zeros(n_embd, dtype=np.float32))
    w.add_tensor(b + "attn_output.weight", r(n_embd, n_embd))
    w.add_tensor(b + "ffn_gate.weight", r(n_ff, n_embd))
    w.add_tensor(b + "ffn_up.weight", r(n_ff, n_embd))
    w.add_tensor(b + "ffn_down.weight", r(n_embd, n_ff))
w.write_header_to_file()
w.write_kv_data_to_file()
w.write_tensors_to_file()
w.close()
