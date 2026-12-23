class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ
    puts "succ #{n}"
    V.new(n + 1)
  end
  def to_s = "V#{n}"
end
r = (V.new(1)..V.new(5))
r.each { |v| puts "each #{v}"; break if v.n == 2 }
p r.find { |v| v.n == 2 }.to_s
p r.first(2).map(&:to_s)
p r.take_while { |v| v.n < 3 }.size
