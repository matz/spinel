# A blockless minmax of a Range of objects is [min, max], also where succ
# steps over the end.
class St
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = St.new(n + 2)
  def inspect = "s#{n}"
end
class Range; def mm = minmax; def m2 = [min, max]; def mb = minmax { |a, b| b <=> a }; end
r = (St.new(1)..St.new(6))
p r.mm, r.m2, r.mb
p r.minmax, r.minmax { |a, b| b <=> a }
b = [r, 1][ARGV.size]
p b.minmax, b.minmax { |a, c| c <=> a }
p (St.new(5)..St.new(1)).minmax, (St.new(1)...St.new(6)).minmax
p (St.new(5)..St.new(1)).mm, (St.new(1)...St.new(6)).mm
begin
  p (St.new(1)..).mm
rescue RangeError => e
  p e.message
end
