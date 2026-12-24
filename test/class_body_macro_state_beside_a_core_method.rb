# A program that redefines a read-only method of one core class: an instance
# variable of a class body that holds an object of another is still known to a
# macro after a call of that name.
class String
  def size
    self << "!"
    length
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
p (+"ab").size
