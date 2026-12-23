# Module#const_added comes before Object in the lookup, so a const_added or an
# undef of it in Object, Kernel or BasicObject is not the hook of a module,
# nor the target of a super from its hook.

class Object
  def const_added(name) = p([:object, name])
end
module Kernel
  def const_added(name) = p([:kernel, name])
end
class BasicObject
  def const_added(name) = p([:basic, name])
end
module Included
  def const_added(name) = p([:included, name])
end
class Object
  include Included
end
module Prepended
  def const_added(name) = p([:prepended, name])
end
class Object
  prepend Prepended
end

module M
  def self.const_added(name)
    p [:own, name]
    p defined?(super)
    p(super)
  end
  X = 1
end
class Foo
  Y = 2
end
p M.send(:const_added, :sent)

class Object
  remove_method :const_added
  undef const_added
end
module Kernel
  undef const_added
end
class Bar
  Z = 3
end
module M
  W = 4
end
p :done
