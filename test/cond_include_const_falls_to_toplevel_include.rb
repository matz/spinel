# A constant a conditional include's module holds, read in the class: where
# the include did not run, the lookup goes on to Object's own include.
module Units
  Scale = 10
  Name = "units"
end
module Metric
  Scale = 1000
  Name = "metric"
end
include Metric
class Converter
  include Units if ARGV.size > 99
  def factor = Scale
  def label = Name
end
p Converter.new.factor
p Converter.new.label
module Imperial
  Scale = 12
end
class Ruler
  include Imperial if ARGV.empty?
  def factor = Scale
end
p Ruler.new.factor
class Labeler
  include Units if ARGV.size < 99
  def label = Name + "!"
end
p Labeler.new.label
module Lonely
  Tag = "lonely"
end
class Tagger
  include Lonely if ARGV.size > 99
  def tag = Tag
end
begin
  p Tagger.new.tag
rescue NameError => e
  p e.message
end
