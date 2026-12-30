# `v = (h.default = [])` on a boxed receiver beside a program's `attr_accessor :default`: the Hash keeps
# the Array the assignment answers, not another one made from the literal.
class Spec
  attr_accessor :default
end

def made(k) = k == 0 ? { 1 => 2, "a" => [:b] } : Spec.new

[0, 1].each do |k|
  h = [made(k), 3][0]
  v = (h.default = [])
  v << 1
  p h.default, v.equal?(h.default)
  w = (h.default = {})
  w[:a] = 1
  p h.default, w.equal?(h.default)
  s = (h.default = +"ab")
  s << "c"
  p h.default
  h.default = []
  h.default << 2
  p h.default
end

begin
  y = [5, {}][0]
  v = (y.default = [])
  p v
rescue NoMethodError => e
  puts e.message
end
