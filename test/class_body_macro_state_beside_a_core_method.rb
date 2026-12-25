# A program that redefines a read-only method of one core class: an instance
# variable of a class body that holds an object of another is still known to a
# macro after a call of that name, as is one that holds nothing such a method
# could change.
class String
  def size
    self << "!"
    length
  end

  def ==(other)
    replace("b") unless frozen?
    super
  end
end

module Macros
  def add(v)
    (@list ||= []) << v
  end

  def make
    define_method("title_#{@list.join}") { 1 }
  end
end

class AnArray
  extend Macros
  @list = [:a]
  p @list.size
  make
end
p AnArray.instance_methods(false)

class Elements
  extend Macros
  @list = [:a, 1]
  p @list.include?(:b), @list.index(1)
  make
end
p Elements.instance_methods(false)
p (+"ab").size
