# cover?, include? and === of a numeric Range with an object: begin <=> value,
# then value <=> end.
require "bigdecimal"
require "date"

class Num
  def initialize(value) = @value = value
  def coerce(other) = [other, @value]
  def <=>(other) = @value <=> other
end

class Bounded
  def infinite? = nil
  def <=>(other) = -(other <=> 0)
end

infinity = Float::INFINITY
values = [Num.new(3), Num.new(5.0), Num.new(9), BigDecimal("0.5"), BigDecimal("5"), Bounded.new, Object.new,
          Date.new(2020, 1, 1), "a", nil]
[1.0..5.0, 1.0...5.0, 1..5, 1...5, 1.0.., ..5.0, 1.., ..5, 1..infinity, -infinity..infinity, -infinity...5].each do |range|
  puts "#{range.inspect}: #{values.map { |value| range.cover?(value) }.inspect}"
end
p (0.0..1.0) === BigDecimal("0.5"), (0.0..1.0).include?(BigDecimal("1.5")), (1..5).member?(BigDecimal("3"))
case BigDecimal("0.25")
when 0.0..1.0 then puts "in"
end
# include? and member? of an open Range raise without a number at an end
[nil..nil, nil...nil, 1..nil, nil..5].each do |range|
  %i[include? member? cover? ===].each do |name|
    p [range, name, range.public_send(name, 3), range.public_send(name, BigDecimal("3")), range.public_send(name, Num.new(3))]
  rescue TypeError => e
    p [range, name, e.message]
  end
end
