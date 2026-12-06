# transform_keys!, transform_values! and replace through a method's
# parameter handed Hashes of two kinds store keys or values of another
# kind into the caller's Hash, as `h[k] = v` through it does.

def keys_to_s(h) = h.transform_keys! { |k| k.to_s }
x1 = { a: 1 }
y1 = { 1 => 2 }
keys_to_s(x1)
keys_to_s(y1)
p x1, y1

def values_to_s(h) = h.transform_values! { |v| v.to_s }
x2 = { a: 1 }
y2 = { 1 => 2 }
values_to_s(x2)
values_to_s(y2)
p x2, y2

# a Symbol block
def keys_by_sym(h) = h.transform_keys!(&:to_s)
x3 = { b: 1 }
y3 = { 3 => 4 }
keys_by_sym(x3)
keys_by_sym(y3)
p x3, y3

# a mapping
def keys_by_map(h) = h.transform_keys!({ a: "A", 1 => :one })
x4 = { a: 1, b: 2 }
y4 = { 1 => 2 }
keys_by_map(x4)
keys_by_map(y4)
p x4, y4

# a block with next
def keys_next(h)
  h.transform_keys! do |k|
    next "n" if k == 1
    k.to_s
  end
end
x5 = { a: 1 }
y5 = { 1 => 2, 3 => 4 }
keys_next(x5)
keys_next(y5)
p x5, y5

# a Hash of the block's kind keeps its keys
def keys_again(h) = h.transform_keys! { |k| k.to_s }
x6 = { "a" => 1 }
y6 = { 1 => "b" }
keys_again(x6)
keys_again(y6)
x6["z"] = 3
p x6, y6

# handed on to another method
def keys_inner(h) = h.transform_keys! { |k| k.to_s }
def keys_outer(h) = keys_inner(h)
x7 = { c: 1 }
y7 = { 5 => 6 }
keys_outer(x7)
keys_outer(y7)
p x7, y7

# replace
def replace_with(h) = h.replace({ "k" => "v" })
x8 = { a: 1 }
y8 = { 1 => 2 }
replace_with(x8)
replace_with(y8)
p x8, y8

# a parameter handed a Hash and an Integer
def maybe_values(o) = o.is_a?(Hash) ? o.transform_values! { |v| v.to_s } : o
h = { "a" => 1 }
maybe_values(h)
maybe_values(2)
p h
