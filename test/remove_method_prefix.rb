# A repeated spelling stops the call before the next method.
class Series
  def left = 1
  def middle = 2
  def right = 3
  def self.method_removed(name) = p(name)
end
begin
  class Series
    remove_method :left, "middle", "left", :right
    p :unexpected
  end
rescue NameError => e
  p e.message, e.name, e.receiver
end
s = Series.new
p s.respond_to?(:left), s.respond_to?(:middle), s.right

# An inherited method cannot be removed, and the suffix survives.
class Child < Series
  def last = 4
end
begin
  class Child
    self.remove_method :right, :last
  end
rescue NameError => e
  p e.name, e.receiver
end
p Child.new.last

# Checking a runtime-dependent prefix must preserve a fresh String name.
class Quiet
  if ARGV.empty?
    def first = 5
  end
  def last = 6
end
begin
  class Quiet
    remove_method :first, "no_such_entry_xyz", :last
  end
rescue NameError => e
  p e.name, e.receiver
end
# A core constant name already has an ID even without a local method.
begin
  class Quiet
    remove_method "Object", :last
  end
rescue NameError => e
  p e.name
end
p Quiet.new.last

class Custom
  def self.remove_method(*names) = p(names)
  def item = 7
  remove_method :item, :item
end
p Custom.new.item
