# A subclass's `class << self; attr_accessor` over the class method it inherits, reached through `obj.class` and
# `self.class`: the subclass's own slot is read and written, its superclass's method runs for the superclass only.
class Widget
  def self.level=(v)
    @level = v
  end
  def self.level = [:widget, @level]
  def set(v)
    self.class.level = v
    nil
  end
  def set_value(v) = (self.class.level = v)
  def get = self.class.level
end
class Dial < Widget
  class << self
    attr_accessor :level
  end
end
class Gear < Dial
end
Widget.new.set(1)
Dial.new.set(2)
Gear.new.set(3)
p Widget.level, Dial.level, Gear.level
p Widget.new.get, Dial.new.get, Gear.new.get
p Widget.new.set_value(4), Dial.new.set_value("five")
p Widget.new.get, Dial.new.get, Gear.new.get
x = Dial.new
x.class.level = 6
p x.class.level, Widget.level
# a private accessor of the subclass's raises there
class Lamp
  def self.glow=(v)
    v
  end
  def set = self.class.glow = 7
end
class Bulb < Lamp
  class << self
    private
    attr_writer :glow
  end
  def self.peek = @glow
end
p Lamp.new.set
begin
  p Bulb.new.set
rescue NoMethodError
  puts "private"
end
p Bulb.peek
# a class with no subclass: its one slot takes nil
class Counter
  @level = ARGV.empty? ? 1 : nil
  class << self
    attr_accessor :level
  end
  def clear = self.class.level = nil
end
p Counter.level, Counter.new.clear, Counter.level
