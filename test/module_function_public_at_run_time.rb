# a method body makes a module function public, by a name it is given
module Redir
  def _loc(x) = "loc:#{x}"
  module_function :_loc
end
class Module
  def show(n) = public(n)
end
class C; include Redir; end
p C.new.respond_to?(:_loc)
Redir.show(:_loc)
p C.new.respond_to?(:_loc), Redir.method_defined?(:_loc)
p C.new._loc(3)
