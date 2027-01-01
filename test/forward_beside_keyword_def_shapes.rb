# The same beside methods that take a `**`, or positionals and keywords, and through a literal send.
class Shelf0
  def index(*a, **k) = [a, k]
end
class Wrap0
  def initialize(list) = @list = list
  def index(...) = @list.index(...)
end
p Wrap0.new([1, 2]).index(2)
p Wrap0.new(Shelf0.new).index(3)
class Shelf1
  def index(name:) = name
end
class W1
  def initialize(a) = @a = a
  def index(...) = @a.__send__(:index, ...)
end
p W1.new([1, 2]).index(2)
p W1.new(Shelf1.new).index(name: 3)
class Shelf2
  def index(name:) = name
end
class W2
  def initialize(a) = @a = a
  def index(...) = @a.public_send(:index, ...)
end
p W2.new([1, 2]).index(2)
p W2.new(Shelf2.new).index(name: 3)
class Shelf3
  def map(**k) = k
end
class Wrap3
  def initialize(list) = @list = list
  def map(...) = @list.map(...)
end
x = Wrap3.new([1, 2]).map { |v| v * 2 }
p x
x = Wrap3.new(Shelf3.new).map { |v| v }
p x
class Shelf4
  def find_index(name:) = name
end
class Wrap4
  def initialize(list) = @list = list
  def find_index(...) = @list.find_index(...)
end
w = Wrap4.new([1, 2, 3])
x = w.find_index { |v| v == 2 }
p x
p Wrap4.new(Shelf4.new).find_index(name: 4)
# leading parameters, a constant's Array, two forwards in one body, and the counts each target refuses
class ShelfE
  def index(name:) = name
  def first(n: 1) = [:s, n]
end
LIST = [4, 5]
module AtList
  def self.index(...) = LIST.index(...)
end
class WrapE
  def initialize(list) = @list = list
  def index(a = 2, ...) = @list.index(a, ...)
  def first(...) = @list&.first(...)
  def both(...)
    c = @list.first(...)
    [@list.index(...), c]
  end
end
w = WrapE.new([1, 2])
p w.index, w.index(1), w.first, w.first(1), WrapE.new(nil).first(3), w.both(1), w.method(:index).call(2)
p AtList.index(5), AtList.index { |x| x == 4 }
p WrapE.new(ShelfE.new).first(n: 4)
[-> { w.index(1, 2) }, -> { WrapE.new(ShelfE.new).first(4) }, -> { WrapE.new(ShelfE.new).first(m: 4) }].each do |f|
  f.call
rescue ArgumentError => e
  puts e.message
end
