# spinel: reject-define-method-name
# A reduce that calls a method by name on what the class's state holds changes
# it: Ruby defines title_acc.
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
  @list = ["A".downcase, "c"]
  @list.reduce(:concat)
  make
end
p Base.instance_methods(false).sort
