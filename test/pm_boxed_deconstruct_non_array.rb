# An array pattern on a boxed object whose deconstruct answers no Array
# raises TypeError.
class I
  def deconstruct = 5
end
class J
  def deconstruct = [1, 2]
end
class K; end
class N
  def deconstruct = nil
end
Pt = Struct.new(:x, :y)
D2 = Data.define(:a, :b)
def m(o)
  case o
  in [x] then p [:one, x]
  in [a, b] then p [:two, a, b]
  in _ then p :other
  end
rescue TypeError => e
  p e.message
end
[I.new, J.new, K.new, N.new, Pt.new(3, 4), D2.new(a: 5, b: 6), [7], 8].each { |o| m(o) }
o = [N.new, 1][0]
begin
  case o
  in [x] then p x
  end
rescue TypeError => e
  p e.message
rescue NoMatchingPatternError => e
  p e.class
end
