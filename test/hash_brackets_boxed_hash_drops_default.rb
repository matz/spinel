# Hash[h] with h a Hash held in a value of more than one type (made by
# `k.new { }` on the Hash class read out of an Array): a new Hash of its
# pairs, with neither its default proc nor its default.
k = [Hash, 1][0]
h = k.new { |hh, kk| hh[kk] = [] }
p Hash[h].default_proc
p Hash[Hash.new { |hh, kk| hh[kk] = [] }].default_proc
p h.to_h.default_proc.class
h[:a].push(1)
g = Hash[h]
p g, g[:zz], g.default_proc
g[:b] = 2
p h
h2 = k.new(5)
h2["x"] = 1
p Hash[h2].default, Hash[h2]["nope"], Hash[h2]
fz = [{ "s" => 1 }.freeze, 1][0]
c = Hash[fz]
p c.frozen?, c
c["t"] = 2
p c, fz
