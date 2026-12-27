# spinel: reject-define-method-name
# The class's state is read with a core method the program redefines, which
# changes it: Ruby defines title_ab.
class Array
  def size
    push(:b)
    2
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
  @list = [:a]
  @list.size
  make
end
p Base.instance_methods(false).sort
