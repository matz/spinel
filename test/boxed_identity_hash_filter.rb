# select, filter and reject with a block on a Hash known only at run time keep
# its compare_by_identity, and so its equal keys that are not the same object.
def b(x) = [x, 1][0]
h = {}.compare_by_identity
k = "y".dup
h[k] = "1"
h["y".dup] = :s
x = b(h)
r = x.select { true }
p r, r.size, r.compare_by_identity?
p r[k], r["y".dup]
r = x.filter { |key, v| v }
p r, r.compare_by_identity?
r = x.reject { false }
p r, r.compare_by_identity?
r = x.reject { |key, v| v == :s }
p r, r.compare_by_identity?
r = x.select(&proc { true })
p r.size, r.compare_by_identity?
r["y".dup] = 3
p r.size, h.size

s = b({ a: 1, b: 2 }.compare_by_identity)
p s.select { |key, v| v > 1 }, s.reject { |key, v| v > 1 }.compare_by_identity?
i = b({ 1 => 2 }.compare_by_identity)
p i.select { true }.compare_by_identity?, i.select { false }.compare_by_identity?

# any other Hash's result compares by eql?
o = b({ "a" => 1, "b" => 2 })
r = o.select { |key, v| v > 1 }
p r, r.compare_by_identity?, r["b".dup]
