# new on a subclass of Range held in a local that may also hold an
# Integer: Range#initialize takes the ends, as on the constant.
class MyR < Range; end
m = MyR
m = (m.is_a?(Integer) ? m + 0 : m)
p m.new(1, 2)
r = m.new(1, 5, true)
p r, r.class, r.to_a
begin
  m.new(1)
rescue ArgumentError => e
  p e.message
end
a = Class.new(Range) { }
a = (a.is_a?(Integer) ? a + 0 : a)
p a.new(1, 2)
