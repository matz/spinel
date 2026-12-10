# The require is from the directory of the project (ruby -I .), and each
# file of the program is below bin.
require "bin/native/meter"

puts Meter.new.feed([1, 2, 3])
p Meter.instance_method(:feed).source_location.nil?
