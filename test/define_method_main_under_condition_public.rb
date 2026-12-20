# Main's define_method defines a public method, in a branch, a case arm or a
# loop body too: another receiver calls it, as main does.
on = [1].first == 1
if on
  define_method(:y1) { |x| x }
end
unless !on
  define_method(:y2) { |x| x + 1 }
end
if on
  define_method(:k1) { |a:, b: 2| a + b }
end
case [1].first
when 1 then define_method(:y3) { |x| x * 2 }
end
i = 0
while i < 1
  define_method(:y4) { |x| x - 1 }
  i += 1
end
v = 5
if on
  define_method(:y5) { |a| a + v }
end
o = Object.new
p o.y1(2), o.y2(2), o.k1(a: 1), o.k1(a: 1, b: 5), o.y3(3), o.y4(3), o.y5(1)
p y1(7), y2(7), k1(a: 3), y5(2)
p 1.y1(8), "s".y3(4)
