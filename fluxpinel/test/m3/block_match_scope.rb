def under(value)
  "inner" =~ /(nn)/
  result = yield value
  [result, $1]
end

class Row
  def size = 3
end

def run(row)
  "outer" =~ /(ut)/
  p under(row) { |value| value }, under(row) { |value| value.size }
  p under(row) { |a, b| [a, b] }, under(row) { [_1, _2] }
  p under(row) { |value| [value.size, $1] }, $1
end

row = Row.new
def row.inspect = "row"
run(row)
class Row
  def size
    "size" =~ /(iz)/
    $1
  end

  def to_ary
    "pair" =~ /(ai)/
    [$1, 2]
  end
end
run(row)
