# `self.class.x = v` read as a value, where the class is chosen as the call runs: a class's own or inherited
# `class << self` accessor, beside a `def self.x=` that answers something else. The value is v.
class Widget
  class << self
    attr_accessor :level, :label
  end
  def set(v) = (self.class.level = v)
  def name_it
    x = (self.class.label = "gear")
    x + "s"
  end
  def set?(v) = (self.class.label = v) ? :set : :unset
end
class Dial < Widget
end
class Knob < Widget
  def self.level=(v)
    @doubled = v * 2
    :answered
  end
  def self.doubled = @doubled
end
class Other
  def self.level=(v)
    v.to_s
  end
  def self.label=(v)
    v
  end
end
p Widget.new.set(5), Dial.new.set(6), Knob.new.set(7)
p Widget.level, Dial.level, Knob.level, Knob.doubled
p Widget.new.name_it, Dial.new.name_it
p Dial.new.set?("on"), Widget.label, Dial.label
p Widget.new.instance_eval { self.class.level = 9 }
p Widget.level
Dial.new.instance_eval { self.class.level = 8 }
p Dial.level
Other.level = 1
Other.label = "x"
