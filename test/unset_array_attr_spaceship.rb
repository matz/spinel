# An attribute typed as an Array and not written on an object is nil there,
# and compares as nil does: 0 with nil, nil with an Array.
class I; attr_accessor :v; def initialize = (@other = 1); end
class S; attr_accessor :v; def initialize = (@other = 1); end
I.new.v = [1]
S.new.v = ["a"]
o = I.new
p o.v <=> nil, o.v <=> [1], [1] <=> o.v, nil <=> o.v, o.v <=> []
q = I.new
p o.v <=> q.v, o&.v <=> nil
q.v = [2]
p o.v <=> q.v, q.v <=> o.v, q.v <=> q.v, q.v <=> nil, nil <=> q.v, q.v <=> [1]
r = S.new
p r.v <=> nil, r.v <=> ["a"], nil <=> r.v
x = o.v <=> nil
p x, x.nil?
