# The subclass changes the inherited method's visibility before overriding it.
class Base
  def m = :base
end

class Item < Base
  private :m
end

def read(item)
  p [item.respond_to?(:m), item.respond_to?(:m, true)]
  p Item.private_method_defined?(:m), Item.private_instance_methods(false).include?(:m)
  p item.send(:m)
  begin
    p item.m
  rescue NoMethodError => error
    p error.name
  end
end

read(Item.new)
class Item
  if ARGV.empty?
    def m = :item
  end
end
read(Item.new)
