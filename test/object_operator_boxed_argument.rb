# A class's own arithmetic and bitwise operators that answer a String, an
# Array, a number or another builtin, given a value of unknown type: the
# answer is unboxed to the type the call has.
class Sql
  def initialize(sql) = @sql = sql
  def +(value) = "#{@sql} + #{value.inspect}"
  def -(value) = [@sql, value.to_s]
  def *(value) = value.to_s.size
  def /(value) = value.to_s.size / 2.0
  def %(value) = value.to_s.to_sym
  def &(value) = value.nil?
  def |(value) = { @sql => value.to_s }
  def ^(value) = (1..value.to_s.size)
  def **(value) = +"#{@sql} ** #{value}"
end

def pick(n) = ["b", nil, 3, 1.5][n]
def plus(value) = Sql.new("a") + value
def minus(value) = Sql.new("a") - value
def times(value) = Sql.new("a") * value
def over(value) = Sql.new("a") / value
def rem(value) = Sql.new("a") % value
def both(value) = Sql.new("a") & value
def either(value) = Sql.new("a") | value
def xor(value) = Sql.new("a") ^ value
def power(value) = Sql.new("a")**value

4.times do |n|
  v = pick(n)
  puts plus(v), plus(v).upcase
  p minus(v), times(v) + 1, over(v) * 2, rem(v), both(v), either(v), xor(v)
  p power(v) << "!"
end
text = Sql.new("a") + pick(0)
text += "c"
puts text
p 1 + 2, pick(2) + 5, pick(0) + "c"
