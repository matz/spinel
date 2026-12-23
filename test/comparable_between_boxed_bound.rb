# Comparable#between? on an object of the program with a bound a boxed slot
# holds: compared through the checked <=>, a bound of another kind being
# what that <=> makes of it
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
class F
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = (@n - o.n).to_f
end
p F.new(5).between?(Box.new(F.new(1)).v, F.new(9))
p F.new(5).between?(F.new(1), Box.new(F.new(3)).v)
b = Box.new(7)
begin
  p F.new(5).between?(b.v, F.new(9))
rescue NoMethodError => e
  p e.class
end
