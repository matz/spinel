# A conversion asks respond_to?, respond_to_missing? and method_missing by the versions that stand when each is called:
# a respond_to? of one parameter is given the name alone, and method_missing is looked up after the other two ran.
def int(x)
  Integer(x)
rescue TypeError, ArgumentError => e
  e.class
end
class Width
  def method_missing(name, *args) = name == :to_int ? 7 : super
  def respond_to?(name) = true
end
x = Width.new
p int(x)
class Width
  def respond_to?(name, all) = all
end
p int(x)
class Width
  def respond_to?(name, all = false) = !all
end
p int(x)
class Width
  def respond_to?(*args) = args.size == 2
end
p int(x)
class Width
  undef_method :respond_to?
  def respond_to?(name) = name == :to_int
end
p int(x)

$asked = []
class Late
  def respond_to_missing?(name, all = false)
    $asked << [name, all] if name == :to_int
    name == :to_int
  end
end
y = Late.new
p int(y), $asked
class Late
  def method_missing(name, *args) = name == :to_int ? 7 : super
end
p int(y), $asked
class Late
  remove_method :method_missing
end
p int(y), $asked

class Both
  def respond_to?(name, all = false)
    $asked << :respond_to if name == :to_int
    true
  end
  def respond_to_missing?(name, all = false)
    $asked << :missing if name == :to_int
    true
  end
end
$asked.clear
z = Both.new
p int(z), $asked
class Both
  def method_missing(name, *args) = name == :to_int ? 8 : super
end
p int(z), $asked

# (a method_missing given after the last respond_to?, and an object made before the first)
class Order
  def method_missing(name, *args) = name == :to_int ? 7 : super
end
w = Order.new
p int(w)
class Order
  def respond_to?(*args) = args.size == 2
end
p int(w)
class Order
  def respond_to?(name) = name == :to_int
end
p int(w)
class Order
  def method_missing(name, *args) = name == :to_int ? 8 : super
end
p int(w)

# (a class opened bare, and later with its superclass)
class Bare
  def method_missing(name, *args) = name == :to_int ? 1 : super
  def respond_to_missing?(name, all = false) = name == :to_int || super
end
w = Bare.new
p int(w)
class Bare
  def method_missing(name, *args) = name == :to_int ? 2 : super
end
p int(w)
class Bare < Object
  def other = 1
end
p int(w)
