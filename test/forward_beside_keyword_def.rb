# `def index(...) = @list.index(...)` where the program has a method of the name with keywords only: an Array
# receiver takes the positionals and the block all the same, and the program's own takes its keywords.
class Shelf0
  def index(name:) = name
end
class Wrap0
  def initialize(list) = @list = list
  def index(...) = @list.index(...)
end
p Wrap0.new(["x", "y"]).index("y"), Wrap0.new(["x", "y"]).index { |v| v == "y" }
p Wrap0.new(Shelf0.new).index(name: "b")
class Shelf1
  def first(name:) = name
end
class Wrap1
  def initialize(list) = @list = list
  def first(...) = @list.first(...)
end
w = Wrap1.new([1, 2, 3])
p w.first, w.first(2)
p Wrap1.new(Shelf1.new).first(name: 4)
class Shelf2
  def sum(by:) = by
end
class Wrap2
  def initialize(list) = @list = list
  def sum(...) = @list.sum(...)
  def go(...) = sum(...)
end
p Wrap2.new([1, 2]).sum, Wrap2.new([1, 2]).sum(10), Wrap2.new([1, 2]).sum { |x| x * 2 }, Wrap2.new([1, 2]).go(3)
class Shelf3
  def fetch = :none
end
class Wrap3
  def initialize(list) = @list = list
  def fetch(...) = @list.fetch(...)
end
p Wrap3.new([1]).fetch(0), Wrap3.new([1]).fetch(4) { |i| i * 2 }, Wrap3.new([1]).fetch(7, :d)
p Wrap3.new(Shelf3.new).fetch
class Shelf4
  def index(name:) = name
end
class Wrap4
  def initialize(list) = @list = list
  def go(...) = @list.index(...)
end
p Wrap4.new(["x", "y"]).go("y")
p Wrap4.new(Shelf4.new).go(name: "a")
class Shelf5
  def map(name:) = name
end
class Wrap5
  def initialize(list) = @list = list
  def map(...) = @list.map(...)
end
w = Wrap5.new([1, 2, 3])
x = w.map { |v| v * 2 }
p x
p Wrap5.new(Shelf5.new).map(name: 4)
class Shelf6
  def select(name:) = name
end
class Wrap6
  def initialize(list) = @list = list
  def select(...) = @list.select(...)
end
w = Wrap6.new([1, 2, 3])
x = w.select { |v| v > 1 }
p x
p Wrap6.new(Shelf6.new).select(name: 4)
class Shelf7
  def each_with_index(name:) = name
end
class Wrap7
  def initialize(list) = @list = list
  def each_with_index(...) = @list.each_with_index(...)
end
w = Wrap7.new([1, 2, 3])
x = w.each_with_index { |v, i| print v, i }
p x
p Wrap7.new(Shelf7.new).each_with_index(name: 4)
