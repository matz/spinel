# A constant a conditional include brings, where the include did not run,
# is read from the constant later in the lookup (a module the top level
# includes); where it ran, from the module it brought
module Units
  Scale = 10
end
module Metric
  Scale = 1000
end
include Metric
class Converter
  include Units if ARGV.size > 99
  def factor = Scale
end
class Conv2
  include Units if ARGV.size < 99
  def factor = Scale
end
p Converter.new.factor, Conv2.new.factor
