# The native part: a class that uses the package gauge.
require "gauge"

class Meter
  def initialize
    @gauge = Gauge.new("meter")
  end

  def feed(values)
    values.each { |v| @gauge.add(v) }
    @gauge.label
  end
end
