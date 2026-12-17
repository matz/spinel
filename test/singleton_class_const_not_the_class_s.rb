# A constant written in a `class << self` body is the singleton class's: the
# class's own methods, whose lookup starts at the class, do not find it.
class Meter
  class << self
    UNIT = "kWh"
    def unit = UNIT
  end

  def self.outside = UNIT
  def inst = UNIT
  def self.seen = defined?(UNIT)
end
p Meter.unit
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
p Meter.seen

# one opened by name is found from each body of that singleton class
class Pump; end
class << Pump
  FLOW = 4
end
class Pump
  class << self
    def flow = FLOW
  end
end
p Pump.flow

# a const_missing of the class answers that miss, also for a constant set by
# const_set there
class Gauge
  def self.const_missing(name) = "missing #{name}"
  class << self
    UNIT = "bar"
    const_set(:RANGE, 10)
    def unit = UNIT
    def range = RANGE
  end
  def self.outside = UNIT
  def self.outside_range = RANGE
  def inst = UNIT
end
class SubGauge < Gauge
  class << self
    def sub_unit = UNIT
  end
  def self.sub_outside = UNIT
end
p Gauge.unit, Gauge.range, Gauge.outside, Gauge.outside_range, Gauge.new.inst
p SubGauge.sub_unit, SubGauge.sub_outside
