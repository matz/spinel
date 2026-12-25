# spinel: reject-define-method-name
# The class's state is compared with a core method that runs the elements' own,
# which the program redefines to change them: Ruby defines title_b.
class String
  def ==(other)
    replace("b")
    true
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
class Base
  extend Macros
  @list = ["A".downcase]
  @list.include?("x")
  make
end
p Base.instance_methods(false).sort
