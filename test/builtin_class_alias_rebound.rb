# A constant that is a builtin class only on some path, or is the program's own class, keeps its meaning.
class Mine
  def initialize(*args) = @args = args
  def to_s = "mine #{@args}"
end
if ARGV.empty?
  Picked = Mine
  Other = Array
else
  Picked = Range
  Other = Mine
end
puts Picked.new(1, 3)
p Other.new(2, 0)

Filled ||= String
p Filled.new("s")

# a class of the builtin's name in a module
module Geo
  class Range
    def initialize(a, b) = @size = a + b
    attr_reader :size
  end
  Span = Range
  def self.size = Span.new(1, 3).size
end
p Geo.size, Geo::Span.new(2, 3).size

# out of the module that holds it, before its write, and private
module Held
  Text = String
  Kept = Array
  private_constant :Kept
  def self.kept = Kept.new(1, 0)
end
def message = (yield; "none") rescue $!.message
p message { Text.new }, message { Held::Kept.new }, Held.kept
module Hidden
  Sealed = String
end
Hidden.send(:private_constant, :Sealed)
p message { Hidden::Sealed.new }
p message { Late.new }
Late = Object
p Late.new.class

Gone = Hash
Object.send(:remove_const, :Gone)
Gone = Array
p Gone.new(2, 1)
