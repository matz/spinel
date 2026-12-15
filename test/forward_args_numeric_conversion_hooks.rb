# The runtime invokes these conversions without any positional arguments.
# A same-name builtin call must not see the forwarding marker as an input.
class Number
  def initialize = @n = 2.5
  def to_int(...) = @n.to_int(...)
  def to_f(...) = @n.to_f(...)
end

p Integer(Number.new)
p Float(Number.new)
