# An Enumerable method that runs each, called on an instance of a class that
# mixes Enumerable in and has no each, raises NoMethodError for each after
# the receiver and the arguments run, as in CRuby.
class Bag
  include Enumerable
end
class Sack < Bag; end
def t
  yield
rescue NoMethodError => e
  p [e.message, e.name, e.receiver.class]
end
b = Bag.new
t { b.sort }
t { b.select { } }
t { b.map { } }
t { b.to_a }
t { b.first }
t { b.min }
t { b.include?(1) }
t { b.count }
t { b.sum }
t { b.each_with_index { } }
t { Sack.new.to_a }
t { b.frob }
class Box
  include Enumerable
  def each = yield(1)
end
p Box.new.sort, Box.new.select { true }
def mk(tag) = (puts "mk #{tag}"; Bag.new)
def arg(v) = (puts "arg #{v}"; v)
t { mk(1).include?(arg(2)) }
t { mk(2).count(arg(3)) }
class Own
  include Enumerable
  def sort = :own
end
t { p Own.new.sort }
