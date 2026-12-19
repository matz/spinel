# A default proc installed on a local assigned a String-keyed literal of
# Integer values: the local holds the Hash that carries the proc.
h = {"x" => 1}
h.default_proc = ->(hash, key) { [hash.size, key] }
p h["zz"]
p h["x"]
g = {"a" => "b"}
g.default_proc = proc { |hh, k| k * 2 }
p g["cd"]
n = {1 => 2}
n.default_proc = proc { |hh, k| k + 100 }
p n[5]
reader = h.default_proc
reader = nil if ARGV.size > 99
p reader.call({}, 2)
r = [h.default_proc, 1][0]
p r.call({}, 3)
