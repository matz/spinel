class X
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = X.new(n + 1)
  def inspect = "X#{n}"
end
class R < Range
  attr_accessor :tag
end
keep = []
200.times do |i|
  r = R.new("a#{i}", "a#{i + 3}")
  r.tag = "t#{i}"
  o = R.new(X.new(i), X.new(i + 2))
  o.tag = [i]
  keep << r << o if i % 50 == 0
  junk = Array.new(200) { |j| "s#{j}" * 3 }
  GC.start if i % 20 == 0
end
keep.each { |r| p r, r.to_a, r.tag, r.class, r.dup.tag }
b = keep.map { |r| [r, r.first] }
GC.start
p b.size, b.last
