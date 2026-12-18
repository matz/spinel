# A conditional `def to_ary` of a program class, beside another class's to_ary:
# a multiple assignment or a block's |x, y| calls it where its branch ran,
# and takes the value as itself where none did.
class Row
  def to_ary = [1, 2] if ARGV.empty?
end
class Pair
  def to_ary = [3, 4]
end
x, y = Row.new
p [x, y]
[Row.new].each { |a, b| p [a, b] }
x, y = Pair.new
p [x, y]
class Col
  def to_ary = [5, 6] if ARGV.size > 5
end
x, y = Col.new
p [x.class, y]
[Col.new, Pair.new].each { |a, b| p [a.class, b] }
class Lin; end
x, y = Lin.new
p [x.class, y]
class Lin
  if ARGV.empty?
    def to_ary = [1, 2]
  else
    def to_ary = [7, 8]
  end
end
x, y = Lin.new
p [x, y]
a, *b = Lin.new
p [a, b]
{ k: Lin.new }.each { |k, (m, n)| p [k, m, n] }
def two((u, v)) = [u, v]
p two(Lin.new)
