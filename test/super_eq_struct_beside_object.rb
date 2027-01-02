# spinel: share
# `super` in the `==` or `eql?` of a class below Struct or Data runs that one's
# own, which stands ahead of the `==` or `eql?` that the program gives Object.

class Object
  def ==(o) = o.equal?(3)
  def eql?(o) = o.equal?(4)
end
class Row < Struct.new(:a)
  def ==(o) = super
  def eql?(o) = super
end
class Line < Struct.new(:a)
  def ==(...) = super(...)
  def eql?(...) = super
end
Pair = Struct.new(:a, :b) do
  def ==(o) = super
end
Spot = Data.define(:a) do
  def ==(o) = super(o)
  def eql?(o) = super(o)
end
class Word < String
  def ==(o) = super
end

row = Row.new(1)
p [row == Row.new(1), row == Row.new(2), row == 3, row != Row.new(1), row == row]
p [row.eql?(Row.new(1)), row.eql?(Row.new(1.0)), row.eql?(4)]
line = Line.new(1)
p [line == Line.new(1), line == Line.new(2), line == 3, line != Line.new(1), line == line]
p [line.eql?(Line.new(1)), line.eql?(Line.new(1.0)), line.eql?(4)]
pair = Pair.new(1, [2])
p [pair == Pair.new(1, [2]), pair == Pair.new(1, [3]), pair == 3]
spot = Spot.new(a: "x")
p [spot == Spot.new(a: "x"), spot == Spot.new(a: "y"), spot == 3, spot != Spot.new(a: "x")]
p [spot.eql?(Spot.new(a: "x")), spot.eql?(4)]
word = Word.new("a")
p [word == Word.new("a"), word == "a", word == "b", word == 3]
boxed = [row, line, pair, spot, word, 5]
p boxed.map { |v| v == 3 }
p boxed.each_index.map { |i| boxed[i] == boxed[i].dup }
