# Sends by a name the run makes, at enough places for the run-time method table: a method of a class under a builtin, whose
# object is boxed as the builtin's value, and a method whose definition the program changes as it runs
module Extra
  def extra(*a) = [:extra, a]
end
class Plain
  def one = :plain_one
  def two(a, b = 2) = [a, b]
  def extra = :plain_extra
  def changed = 1
  def hidden = 1
  def gone = 1
end
class Items < Array
  include Extra
  attr_accessor :tag
  def one = :items_one
  def two(a) = [:items, a, size]
  def changed = 1
  private def secret = :no
end
class More < Items
  def one = [:more, super]
end
class Table < Hash
  def one = :table_one
end
class Text < String
  def one = "#{self}!"
end
class Span < Range
  def one = :span_one
end
class Oops < ArgumentError
  def one = message
end
Pair = Struct.new(:left, :right)
class Two < Pair
  def one = [left, right]
end
def name(s) = s.downcase.to_sym

def try
  yield
rescue ArgumentError => e
  e.message
rescue NoMethodError => e
  e.class
end
def ask(o, s) = (o.public_send(s) rescue $!.class)
def all(list)
  list.each do |o|
    p(try { o.public_send(name("ONE")) })
    p(try { o.public_send(name("TWO"), 5) })
    p(try { o.public_send(name("EXTRA")) })
    p(try { o.public_send(name("CHANGED")) })
    p(try { o.public_send(name("HIDDEN")) })
    p(try { o.public_send(name("GONE")) })
    p(try { o.public_send(name("SECRET")) })
    p(try { o.public_send(name("TAG")) })
    p(try { o.public_send(name("TAG="), 7) })
    p(try { o.public_send(name("SINGLE")) })
    p(try { o.send(name("SECRET")) })
    p(try { o.send(name("ONE")) })
    p(try { o.send(name("TWO")) })
    p(try { o.send(name("CHANGED")) })
  end
end
own = Items.new([4])
def own.single = :only_here
list = [Plain.new, Items.new([1, 2]), More.new([1]), Table.new, Text.new("t"), Span.new(1, 3), Oops.new("m"), Two.new(1, 2), own, [9], "s", nil, 3]
list.each { |o| p ask(o, name("LATER")) }
all(list)
puts "-- later"
# a definition a call ran ahead of, one again, one gone, one private, and one the class had not
class Plain
  def changed = 2
  def later = :plain_later
  private :hidden
  undef_method :gone
end
list.each { |o| p ask(o, name("LATER")) }
all(list)
p [:one, :two, :extra, :changed, :later, :single].size
