# a Struct member named to_ary takes the Struct apart, also once another class defines to_ary
S = Struct.new(:to_ary)
x, y = S.new([5, 6])
p [x, y]

q, *r = S.new([1, 2, 3])
p [q, r]

[S.new([7, 8])].each { |m, n| p [m, n] }

class Pair < Struct.new(:to_ary, :tag); end
a, b = Pair.new([3, 4], :t)
p [a, b]

class Plain
  def to_ary = [9, 10]
end
c, d = Plain.new
p [c, d]

class Other
  def to_ary
    [nil, 1]
  end
end
