# A program that redefines String#to_s to change the String: join takes a
# String as it is and does not run it, so an instance variable of a class body
# that holds one is still known to a macro after a join.
class String
  def to_s
    replace("b") unless frozen?
    self
  end
end

module Macros
  def make
    define_method("title_#{@list.size}") { 1 }
  end
end

class Joined
  extend Macros
  @list = ["A".downcase, :c]
  p @list.join("-")
  make
end
p Joined.instance_methods(false)
