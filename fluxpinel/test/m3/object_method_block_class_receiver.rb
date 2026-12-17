# A method defined in Object is called with a block on a Class receiver
# after a builtin feature has been required

require "monitor"

class Object
  def my_with(&b)
    b.call
  end

  def my_yield
    yield 3
  end
end

class Store
end

module Util
end

p Store.my_with { :ok }
p Util.my_with { :mod }
p Store.my_yield { |x| x * 2 }
p Store.new.my_with { :obj }
p Store.respond_to?(:my_with)

# a name that Class has undefined is a NoMethodError
class Object
  def mm_target
    yield
  end
end

class Class
  undef_method :mm_target
end

begin
  Store.mm_target { 1 }
rescue NoMethodError => e
  p e.class
end
