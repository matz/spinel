# A replace or default_proc= whose receiver is `(a; x)` stores into x, so
# x is widened for what it is given, as a bare receiver is
b = [1, 2]
("e".dup; b).replace(("e".dup; [3.5]))
p b
g = {1 => 2}
(Object.new; g).default_proc = nil
p g[5]
h = {1 => 2}
(1; h).default_proc = proc { |hh, k| k * 10 }
p h[3], h[1]
s = {"a" => 1}
(nil; s).default_proc = ->(hh, k) { k * 2 }
p s["xy"]
