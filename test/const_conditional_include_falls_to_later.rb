# A constant a conditional include brings, where the include did not run,
# is read from the constant later in the lookup (a module the top level
# includes); where it ran, from the module it brought
module Units
  Scale = 10
  Label = +"units"
  Kind = String
end
module Metric
  Scale = 1000
  Label = +"metric"
  Kind = Integer
end
include Metric
class Converter
  include Units if ARGV.size > 99
  def factor = Scale
  def label = Label
  def kind = Kind.name
end
class Conv2
  include Units if ARGV.size < 99
  def factor = Scale
  def label = Label
  def kind = Kind.name
end
p Converter.new.factor, Conv2.new.factor
# The method returns the selected String itself.
Converter.new.label << "!"
Conv2.new.label << "?"
p Metric::Label, Units::Label
p Converter.new.kind, Conv2.new.kind
