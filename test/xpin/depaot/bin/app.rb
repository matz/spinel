require "gauge"
require_relative "../lib/aot"

puts Meter.new.feed([1, 2, 3])
puts Gauge.new("app").add(5).label
p Meter.instance_method(:feed).source_location.nil?
p Gauge.instance_method(:add).source_location.nil?
