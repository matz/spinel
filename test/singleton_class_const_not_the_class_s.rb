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
