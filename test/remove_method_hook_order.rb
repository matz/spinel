# Each hook sees its own removal. A raised exception skips the rest.
class Steps
  def left = 1
  def middle = 2
  def right = 3
  def self.method_removed(name)
    p name, new.respond_to?(:middle), new.respond_to?(:right)
    raise "halt" if name == :middle
  end
end
begin
  class Steps
    remove_method :left, :middle, :right
  end
rescue RuntimeError => e
  p e.message
end
p Steps.new.respond_to?(:middle), Steps.new.right

# A callback can reinstall the same method before the next check.
class Restored
  def item = 1
  def self.method_removed(name)
    p name
    define_method(:item) { 2 }
  end
  remove_method :item, :item
end
p Restored.new.item

class Factory
  def self.singleton_method_removed(name) = p(name)
  def self.one = 1
  def self.two = 2
end
begin
  class << Factory
    remove_method :one, :missing, :two
  end
rescue NameError => e
  p e.message, e.name, e.receiver.equal?(Factory.singleton_class)
end
p Factory.respond_to?(:one), Factory.two
begin
  p Factory.one
rescue NoMethodError
  p :removed
end

# A failed first check must leave the entire suffix intact.
class Conditional
  if ARGV.any?
    def first = 1
  end
  def last = 2
  def self.method_removed(name) = p(name)
end
begin
  class Conditional
    remove_method :first, :last
  end
rescue NameError => e
  p e.name
end
p Conditional.new.last
