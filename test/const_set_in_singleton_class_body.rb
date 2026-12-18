# const_set in a `class << self` body sets the singleton class's constant, as
# `X = v` there does: its methods and its body read it, the class does not.
class Meter
  class << self
    const_set(:UNIT, "kWh")
    self.const_set(:STEP, 5)
    const_set("SCALE", [1, 10])
    p UNIT
    p(const_set(:LABEL, "energy"))
    p self::UNIT
    p defined?(STEP)

    def unit = UNIT
    def step = STEP
    def scale = SCALE.map { |v| v * STEP }
    def label = LABEL
  end

  def self.outside = UNIT
  def inst = STEP
end
p Meter.unit, Meter.step, Meter.scale, Meter.label
p Meter.singleton_class::UNIT

# not the class's constant
begin
  Meter.outside
rescue NameError => e
  puts e.message
end
begin
  Meter.new.inst
rescue NameError => e
  puts e.message
end
begin
  Meter::UNIT
rescue NameError => e
  puts e.message
end
p Meter.const_defined?(:UNIT)

# a subclass's singleton class inherits it
class SubMeter < Meter
  class << self
    def sub_unit = UNIT + "/sub"
  end
end
p SubMeter.sub_unit, SubMeter.unit

# a module's, and `class << Name`
module Conf
  class << self
    const_set(:LEVEL, 3)
    def level = LEVEL
  end
end
p Conf.level
class Named; end
class << Named
  const_set(:TAG, :named)
  def tag = TAG
end
p Named.tag

# the same name at three places
RATE = 0
class Plan
  RATE = 1
  class << self
    const_set(:RATE, 2)
    def inner = RATE
  end
  def self.outer = RATE
end
p Plan.inner, Plan.outer, Plan::RATE, RATE

# classes as values
class Job
  class << self
    const_set(:Entry, Struct.new(:id))
    const_set(:Failed, Class.new(StandardError))
    def entry = Entry.new(7).id
    def run
      raise Failed, "boom"
    rescue Failed => e
      e.message
    end
  end
end
p Job.entry, Job.run

# unset until it runs
class Late
  class << self
    def value = VALUE
    begin
      Late.value
    rescue NameError => e
      puts e.class
    end
    const_set(:VALUE, 8)
  end
end
p Late.value
