require "gauge"

g = Gauge.new("deps")
g.add(3).add(4)
puts g.value
puts g.label
p Gauge.instance_method(:add).source_location.nil?
