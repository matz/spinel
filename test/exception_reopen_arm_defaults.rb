# spinel: gc-stress
# Defaults run on the receiver and only for the selected method, including
# the implementation selected by super.
class Marker
  def self.mark(i)
    p i
    [i]
  end
end

class Exception
  def pick(n = Marker.mark(1), m = Marker.mark(2)) = n + m
end

class StandardError
  def pick(n = Marker.mark(3), m = Marker.mark(4)) = m + n
  def describe(label = message, &formatter)
    formatter ? formatter.call(label) : label
  end
end

class RuntimeError
  def pick = super()
end

p Exception.new.pick
p RuntimeError.new.pick
p ArgumentError.new("bad").describe
p ArgumentError.new("detail").describe { |label| label.upcase }

def describe_or_return
  ArgumentError.new("detail").describe { |label| return label.size }
  99
end

p describe_or_return
