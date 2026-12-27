# spinel: reject-define-method-name
# The class's state is read with a core method that runs the elements' own, one
# of them an Integer's, which the program redefines to change the String beside
# it: Ruby defines title_b.
class Integer
  def to_s
    Base.list.last.replace("b")
    "1"
  end
end
module Macros
  def make
    define_method("title_#{@list.last}") { 1 }
  end
end
class Base
  extend Macros
  def self.list = @list
  @list = [1, "A".downcase]
  @list.join
  make
end
p Base.instance_methods(false).sort
