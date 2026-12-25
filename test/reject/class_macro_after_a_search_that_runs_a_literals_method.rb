# spinel: reject-define-method-name
# The class's state is searched for a literal whose class the program gives a
# to_str and an == that changes the String it is compared with: Ruby defines
# title_b.
class Integer
  def to_str = "z"

  def ==(other)
    other.replace("b") if other.is_a?(String) && !other.frozen?
    false
  end
end
module Macros
  def make
    define_method("title_#{@list.last}") { 1 }
  end
end
class Base
  extend Macros
  @list = ["A".downcase]
  @list.include?(1)
  make
end
p Base.instance_methods(false).sort
