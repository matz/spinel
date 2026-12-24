# A store into a Hash through a local that may also be nil, of a yield
# whose blocks answer different kinds: the Hash holds each block's value.
def ts
  g = { 1 => 1 }
  k = g
  k = nil if ARGV.size > 99
  k[2] = yield(2)
  g
end
p ts { 0 }
p ts { |e| e.to_s }
p ts { |e| [e] }
def tk
  g = {}
  k = g
  k = nil if ARGV.size > 99
  k[:a] = yield(:a)
  g
end
p tk { 1.5 }
p tk { |s| s }
