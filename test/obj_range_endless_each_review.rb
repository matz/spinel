class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = V.new(n + 1)
end
r = (V.new(1)..)
r.each { |v| puts v.n; break if v.n == 3 }
p r.first(2).map(&:n)
