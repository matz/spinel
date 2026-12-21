# The nearest included owner precedes the superclass, even if the
# reader's own assignment was skipped.
module FirstValue
  V = 11
end
module LastValue
  V = 30
end
module IndirectValue
  include LastValue
end
class BaseValue
  V = 10
end
class ReadValue < BaseValue
  include FirstValue
  include IndirectValue
  V = 20 unless ARGV.empty?
  def self.read = V
end
p ReadValue.read

# Resume the walk on the inherited owner's own include chain.
V = 1
class ParentValue
  include LastValue
  V = 40 unless ARGV.empty?
end
class ChildValue < ParentValue
  def self.read = V
end
p ChildValue.read

# Crossing a skipped write needs no conversion of its absent value.
module OptionalValue
  V = +"other" unless ARGV.empty?
end
class OptionalReader < BaseValue
  include OptionalValue
  V = 50 unless ARGV.empty?
  def self.read = V
end
p OptionalReader.read
