# `alias_method ... unless method_defined?(...)` in a class body, in a
# program with methods that define a singleton method under a name the run
# gives. No such method is called before the class body, so the guard is
# decided as CRuby decides it there and the alias is made.
class Object
  def stubx(name)
    define_singleton_method(name) { 1 }
  end

  def stuby(name, new_name)
    metaclass = class << self; self; end
    metaclass.send :alias_method, new_name, name
    metaclass.send :define_method, name do |*args|
      2
    end
    metaclass.send :undef_method, new_name
  end
end

class Stub
  def stubz(name) = singleton_class.send(:define_method, name) { 3 }
end

class HW < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
  alias_method :plain_size, :size unless method_defined?(:size)
  def up(other)
    regular_update(other)
    self
  end
end

h = HW.new
h.up({ b: 2 })
p h
p h.respond_to?(:regular_update), h.respond_to?(:plain_size)
