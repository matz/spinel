# An inherited class method called through `obj.class` writes and reads the class-level ivars of the object's class,
# not those of the class that defines it, where no constant names that class as a value.
class Widget
  def self.put(v)
    @level = v
  end
  def self.level=(v)
    store(v)
  end
  def self.store(v)
    @level = v
  end
  def self.level = @level
  def other(o) = o.class.put(:other)
end
class Dial < Widget
end
class Gear < Dial
end
class Holder
  def initialize(o) = @o = o
  def go(v) = @o.class.put(v)
end
def run(o, v) = o.class.put(v)
def levels = p(Widget.new.class.level, Dial.new.class.level, Gear.new.class.level)

x = Dial.new
x.class.level = 2
levels
x.class.put(3)
levels
[Widget.new, Gear.new].each { |o| o.class.level = 4 }
levels
run(Gear.new, 5)
Holder.new(Widget.new).go(6)
levels
x&.class&.put(7)
levels
Widget.new.other(Gear.new)
levels
