# --emit-rbs writes a core superclass that is no exception, which has no class
# of the program's, with the type arguments one RBS declares generic takes.
class Stack < Array
  def top = last
end
s = Stack.new
s.push(1)
p s.top
class Table < Hash; end
t = Table.new
t[:a] = 1
p t.size
class Name < String
  def twice = self * 2
end
p Name.new("ab").twice
class Span < Range; end
p Span.new(1, 3).to_a
class Blank < BasicObject; end
p Blank.superclass
class Box < Object; end
p Box.superclass
Point = Struct.new(:x, :y)
p Point.new(1, 2).x
Pair = Data.define(:l, :r)
p Pair.new(l: 1, r: 2).l
class AppError < RuntimeError; end
p AppError.superclass
