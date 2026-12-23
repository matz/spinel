# Comparable#clamp with a Range, an open side, and the errors, on an object.

class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(V) ? v <=> o.v : nil
  def inspect = "V#{v}"
end
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message.gsub(/#<V[^>]*>/, "V")}"
end
a, b, c = V.new(1), V.new(3), V.new(5)
t { c.clamp(a, b) }
t { c.clamp(a..b) }
t { V.new(0).clamp(a..b) }
t { V.new(2).clamp(a..b) }
t { c.clamp(a..) }
t { V.new(0).clamp(a..) }
t { c.clamp(..b) }
t { V.new(0).clamp(..b) }
t { c.clamp(a...b) }
t { c.clamp(a...) }
t { c.clamp(nil..nil) }
t { c.clamp(a, nil) }
t { c.clamp(nil, b) }
t { c.clamp(b, a) }
t { c.clamp(b..a) }
t { c.clamp(a) }
t { c.clamp(1, 2) }
t { c.between?(a, b) }
t { c.between?(1, 2) }
t { V.new(3).clamp(a, b).equal?(b) }
