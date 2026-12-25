# warn renders its messages before it reads $stderr, so a to_s that replaces
# it sends them all to the new stream
require 'stringio'
class Swap
  def initialize(io) = @io = io
  def to_s
    $stderr = @io
    "swap"
  end
end
one = StringIO.new
two = StringIO.new
$stderr = one
str = [+"x", +"y"].last
warn(Swap.new(two), str)
p one.string, two.string
$stderr = one
warn(str, Swap.new(two), category: :experimental)
p one.string, two.string
$stderr = one
warn(str, Swap.new(two), category: [nil, 1][0])
p one.string, two.string
