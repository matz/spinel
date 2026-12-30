# A call of a method that every object has, on a class that defines it more than once, for other numbers of arguments:
# Object's answers until the first def has run, and then the def that stands, or its ArgumentError.
class Item
  def ask = respond_to?(:ask, true)
end
def try(x)
  yield x
rescue ArgumentError => e
  e.message
end
def ivar(x) = try(x) { |o| o.instance_variable_get(:@a) }
def kind(x) = try(x) { |o| o.is_a?(Integer) }
def ask(x) = try(x) { |o| o.ask }
def none(x) = try(x) { |o| o.nil? }
x = Item.new
p ask(x), ivar(x), kind(x), none(x)
class Item
  def respond_to?(*a) = a.size == 2
  def instance_variable_get(*a) = a.size
  def is_a?(a, b) = b
  def nil?(a) = a
end
p ask(x), ivar(x), kind(x), none(x)
class Item
  def respond_to?(name) = name == :ask
  def instance_variable_get = 9
  def is_a?(a) = a == Integer
  def nil? = true
end
p ask(x), ivar(x), kind(x), none(x)
class Item
  remove_method :respond_to?, :instance_variable_get, :is_a?, :nil?
end
p ask(x), ivar(x), kind(x), none(x)
