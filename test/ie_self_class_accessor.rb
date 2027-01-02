# `self.class.m` in an instance_eval block where m is an accessor of the class side's: its own, aliased, a
# superclass's or an extended module's.
class Widget
  class << self
    attr_accessor :setting
    alias_method :knob, :setting
  end
end
class Dial < Widget
end
class Lamp
  class << self
    attr_writer :level
  end
  def self.read_level = @level
end
module Tuned
  attr_accessor :tune
end
class Radio
  extend Tuned
end
class Other
  def self.setting = 0
  def self.knob = 0
  def self.tune = 0
  def self.level=(v)
    v
  end
end
Dial.setting = 8
p Dial.new.instance_eval { [self.class.setting, self.class.knob] }
p Widget.new.instance_eval { self.class.setting }
Lamp.new.instance_eval { self.class.level = 5 }
p Lamp.read_level
Radio.tune = 3
p Radio.new.instance_eval { self.class.tune }
p Other.setting, Other.knob, Other.tune
