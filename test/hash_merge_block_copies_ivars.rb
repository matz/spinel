# Hash#merge with a block copies the receiver's instance variables, as merge without one does.
class Hash
  attr_accessor :tag
end
t = { a: 1 }
t.tag = :t
r = t.merge(b: 2) { |*| 9 }
p r, r.tag
p t.merge(a: 2) { |k, x, y| x + y }.tag
p t.merge({ a: 2 }, { "c" => 3 }) { |k, x, y| x + y }.tag
u = [t, 1][ARGV.size]
p u.merge({ a: 5 }) { |k, x, y| x * y }.tag
p t.merge(b: 2).tag
t.merge!(a: 4) { |k, x, y| x + y }
p t, t.tag
