# spinel: reject-subclass: super in a reopened Exception method inspect, which reaches Object's or Kernel's method of the name, is not supported
# The super is Object#inspect, not Exception's own.
class Exception
  def inspect = super()
end
puts RuntimeError.new("a").inspect
