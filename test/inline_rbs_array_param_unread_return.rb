# A general Array for a parameter declared Array[String], where the method's
# last statement walks it (`names.each { }` answers names): nobody reads the
# method's value, nor that of the methods that end with such a call, so nobody
# holds the converted copy and the call was refused for nothing. Some are
# named as a core method (IO#tell, Array#take), which no builtin calls.
class Desk
  def initialize
    @seen = []
  end

  #: (Array[String]) -> void
  def tell(names)
    names.each { |name| @seen << name.upcase }
  end

  #: (Array[String]) -> void
  def greet(names)
    names.each { |name| @seen << "hi #{name}" }
  end

  def take(names)
    tell(names)
    greet(names)
  end

  def by_length(names, long)
    long ? tell(names.reverse) : tell(names)
  end

  attr_reader :seen
end

mixed = ["a", 1, "bc"].select { |value| value.is_a?(String) }
desk = Desk.new
desk.take(mixed)
desk.by_length(mixed, mixed.size > 5)
p desk.seen, mixed, [1, 2, 3].take(2)
