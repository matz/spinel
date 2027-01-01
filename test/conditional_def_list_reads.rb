# One list reads two independent version cells. An inherited method
# answers the chain query even before the class defines its own.
class Base
  def a = 1
end
class Item < Base; end

def names = Item.instance_methods(false).sort
p names, Item.method_defined?(:a)

if ARGV.empty?
  class Item
    def a = 2
  end
end
p names

if ARGV.size < 2
  class Item
    def b = 3
  end
end
p names, Item.method_defined?(:a)
