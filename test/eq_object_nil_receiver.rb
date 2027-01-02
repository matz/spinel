# spinel: share
# `==` on a variable that may be nil runs Object's method for nil, whatever the
# operand is, though the other compares of the program hand that method none.

class Object
  def ==(o) = equal?(o)
end
class Row < Struct.new(:v)
  def ==(o) = super
end
def pick(v, yes) = yes ? v : nil
row = pick(Row.new(1), ARGV.empty?)
none = pick(Row.new(1), !ARGV.empty?)
p [row] == [], [none] == [nil]
p row == 5, none == 5
p row != 5, none != 5
