# The first missing name ends the edit, after the earlier callbacks.
class Series
  def left = 1
  def middle = 2
  def right = 3
  def self.method_undefined(name)
    p name
  end
end
s = Series.new
begin
  class Series
    undef_method :left, "middle", "left", :right
    p :unexpected
  end
rescue NameError => e
  p e.class, e.message, e.name, e.receiver.equal?(Series)
end
p s.respond_to?(:left), s.respond_to?(:middle), s.right

# The inherited hook sees only the name before the missing one.
class Child < Series
  def extra = 4
end
begin
  class Child
    undef extra, left, right
  end
rescue NameError => e
  p e.message, e.name, e.receiver
end
p Child.new.respond_to?(:extra), Child.new.right

class Quiet
  def last = 5
end
begin
  class Quiet
    undef_method :never_defined, :last
  end
rescue NameError => e
  p e.name, e.receiver
end
p Quiet.new.last

# A prepended method is still ahead of the first undef.
module Front
  def in_front = 6
end
class Wrapped
  prepend Front
  def self.method_undefined(name)
    p name
  end
  undef in_front, in_front
end
p Wrapped.new.in_front

module Factory
  def self.make = 7
end
begin
  class << Factory
    undef_method :make, :make
  end
rescue NameError => e
  p e.message, e.name, e.receiver
end

# The first callback restores the method before the second lookup.
class Restored
  def item = 8
  def self.method_undefined(name)
    p name, new.respond_to?(:item)
    define_method(:item) { 9 }
  end
  undef_method :item, :item
end
p Restored.new.item
