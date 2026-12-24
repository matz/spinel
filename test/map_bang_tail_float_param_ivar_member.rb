def widen(a) = a.map! { |x| x == 2 ? 2.5 : x }
arr = [1, 2, 3]
p widen(arr)
class Box; attr_accessor :a; def initialize = @a = [1, 2, 3]; def go = @a.map! { |x| x > 1 ? x * 0.5 : x }; end
b = Box.new; b.go; p b.a
c = Box.new
c.a.map! { |x| x > 1 ? "s" : x }
p c.a
S = Struct.new(:v)
s = S.new([1, 2])
s.v.map! { |x| x == 1 ? 1.5 : x }
p s.v
