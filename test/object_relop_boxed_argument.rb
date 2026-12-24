# A class's own comparison operators that answer an object, given a value of
# unknown type: the answer is that object, not the builtin comparison's bool.
# A String, an Array, an Integer or a nil it answers is kept the same way.
class Expr
  attr_reader :sql

  def initialize(sql) = @sql = sql
  def <(value) = Expr.new("#{@sql} < #{value.inspect}")
  def <=(value) = Expr.new("#{@sql} <= #{value.inspect}")
  def >(value) = Expr.new("#{@sql} > #{value.inspect}")
  def >=(value) = Expr.new("#{@sql} >= #{value.inspect}")
  def |(other) = Expr.new("(#{@sql}) OR (#{other.sql})")
end

def pick(n) = ["b", nil, 3, 1.5][n]
def below(value) = Expr.new("a") < value
def either(value) = (Expr.new("a") <= value) | (Expr.new("c") >= value)

4.times { |n| puts below(pick(n)).sql, either(pick(n)).sql }
puts (Expr.new("a") > pick(0)).sql
p 1 < 2, pick(2) < 5

class Text
  def initialize(name) = @name = name
  def <(value) = "#{@name} < #{value.inspect}"
  def <=(value) = [@name, value]
  def >(value) = 7
  def >=(value) = nil
end

def lt(value) = Text.new("t") < value
def le(value) = Text.new("t") <= value
def gt(value) = Text.new("t") > value
def ge(value) = Text.new("t") >= value

4.times { |n| p lt(pick(n)), le(pick(n)), gt(pick(n)) + 1, ge(pick(n)) }
line = lt(pick(2))
line << "!"
puts line, (Text.new("u") < pick(0)).upcase, "#{Text.new("v") < pick(1)}"
