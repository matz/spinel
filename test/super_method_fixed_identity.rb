class Parent
  def read = :parent
  alias fetch read
end
class Child < Parent
  def read = :child
end

child = Child.new
direct = child.method(:fetch)
parent = child.method(:read).super_method
p direct == parent, parent.eql?(direct), parent.hash == direct.hash
p({direct => 1, parent => 2}.size)
p parent == child.method(:read).super_method
p parent.unbind == direct.unbind
p direct == parent.unbind.bind(child)
class Child
  def read = :new
end
p direct == child.method(:read).super_method

module Override
  def read = :override
end
class Original
  def read = :original
  alias fetch read
  prepend Override
  def captured = method(:fetch)
end
class Inherited < Original
end
own = Original.new
inherited = Inherited.new
p own.method(:read).super_method == own.method(:fetch)
p own.method(:read).super_method == Original.instance_method(:fetch).bind([own].first)
p inherited.method(:read).super_method == inherited.captured
p inherited.method(:read).super_method == inherited.method(:fetch)

saved = own.method(:read).super_method
direct = own.method(:fetch)
def own.other = 3
p saved == direct

source = inherited.method(:read)
p source.super_method == [source].first.super_method

mixed = ARGV.empty? ? Inherited.new : Original.new
original = mixed.method(:read).super_method
wrapped = mixed.method(:fetch)
typed = mixed.captured
p original == wrapped, original == typed, wrapped == typed
p wrapped.hash == typed.hash
p({original => 1, wrapped => 2, typed => 3}.size)
p({typed => 1, wrapped => 2, original => 3}.size)

class Parent
  def self.read = :first
  def self.capture
    p self
    method(:read)
  end
end
p Child.capture == Child.method(:read)
class Parent
  def self.read = :second
end
p Child.method(:read).super_method.nil?
