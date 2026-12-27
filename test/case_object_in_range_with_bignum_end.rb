# spinel: int64
# `when lo..hi` with an end past the machine Integer: an object subject
# compares with the two ends themselves, as a number does.
class Meter
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other) = [Meter.new(other), self]
  def <=>(other) = v <=> (other.is_a?(Meter) ? other.v : other)
end

def size(m)
  case m
  when 1..(2**70) then :between
  when (2**70).. then :past
  else :below
  end
end
p size(Meter.new(2)), size(Meter.new(0)), size(Meter.new(1))

case Meter.new(3)
when 1...(2**70) then puts "in"
else puts "out"
end

case Object.new
when 1..(2**70) then puts "in"
else puts "out"
end

def match(m)
  case m
  in 1..1180591620717411303424 then :near
  else :none
  end
end
p match(Meter.new(2)), match(Meter.new(-1))
