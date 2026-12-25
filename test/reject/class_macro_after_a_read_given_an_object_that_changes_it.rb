# spinel: reject-define-method-name
# The class's state is searched for an object whose own == is run on each
# String it holds, and changes it: Ruby defines title_b.
class Query
  def to_str = "a"

  def ==(other)
    other.replace("b")
    true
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
  @list.include?(Query.new)
  make
end
p Base.instance_methods(false).sort
