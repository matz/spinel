require_relative "timenum"

def show(seconds, offset)
  t = TimeNum.build(seconds, offset)
  p [t.to_i, t.nsec, t.utc?, offset.nil? ? :local : t.utc_offset]
rescue ArgumentError => e
  p [e.class, e.message]
end

show(42, nil)
show(-1.25, 0)
show(Rational(3, 4), 3600)
show(0, "+05:45")
show(1, "UTC")
show(1, -86400)

# a null byte in the offset
show(1, "UTC\0junk")
show(1, "+05:45\0junk")
show(1, "Z\0")

# an object's own * gives the nanoseconds
class Seconds < Numeric
  def initialize(value) = @value = value
  def to_r = @value
  def to_int = @value.to_i
  def *(other) = to_r * other
end

class Count
  def initialize(nanoseconds) = @nanoseconds = nanoseconds
  def *(other) = (p other; @nanoseconds)
end

class Bare; end

show(Seconds.new(Rational(3, 4)), 0)
show(Seconds.new(Rational(-5, 4)), "UTC")
show(Count.new(1_500_000_000), nil)
show(Count.new(Rational(5, 2)), 0)
near = Rational(999999999999999999, 1000000000000000000)
long = Rational(10**30 - 1, 10**30)
[near, -near, long, -long, Rational(10**40, 3 * 10**20)].each { |n| show(Count.new(n), 0) }
show(Count.new(1.5e9), 3600)
begin
  TimeNum.build(Bare.new, 0)
rescue NoMethodError => e
  puts e.message
end
