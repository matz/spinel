# A call of a class method that nothing defines raises NoMethodError where it
# runs, whatever its place: on self in a class method, as an index read or
# write (which Hash and ENV have, and this class has not), as the value of a
# multiple assignment or an argument of puts and print.
module Base
  def set(v)
    self[:r] = v
    self
  end
end
module Logged
  def set(v) = super
end
class Chain
  extend Base
  extend Logged
  def []=(k, v); end
  def set(r) = self[:r] = r
end
class Color
  def []=(k, v); end
  def self.set(v)
    self[:r] = v
    self
  end
  def self.bare = (puts zork(1))
  def self.dotted = (puts self.zork)
end
class Store
  def []=(k, v); end
  def label = "store"
  def self.label
    self[:v] = 1
    "class"
  end
  def show = self.class.instance_eval { label }
end
class Other; end

def t
  yield
  puts "no raise"
rescue NoMethodError => e
  puts e.message
end

Chain.new.set(1)
t { Chain.set(2) }
t { Color.set(2) }
t { Store.new.show }
t { Color.bare }
t { Color.dotted }
t { puts Color.zork, 1 }
t { puts Color[:a] }
t { print Color.zork(1) }
t { Color[:x] = 2 }
t { x = Color[:x]; p x }
t { "#{Color[1]}" }
t { p [Color[1]] }
t { Color[1].foo }
x = 5
t { x, y = Color.zork("cat"); p y }
t { @a, y = Color[:b]; p y }
t { a = (b, d = Color.zork(4)); p a, b, d }
p x, @a
