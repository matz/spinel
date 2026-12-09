# `when pat`, pat typed as a base class: a subclass #=== whose parameter
# holds its nil beside the number (Integer?, Float?) takes the subject in
# that form, in statement and value position
class Gauge
  def ===(o) = o == 1
end

class HighGauge < Gauge
  # @rbs (Integer?) -> bool
  def ===(o) = !o.nil? && o > 5
end

class Scale
  def ===(o) = o == 1.5
end

class HighScale < Scale
  # @rbs (Float?) -> bool
  def ===(o) = !o.nil? && o > 5.0
end

# @rbs (Gauge, Integer) -> Symbol
def gauge(pat, x)
  case x
  when pat then :y
  else :n
  end
end

# @rbs (Scale, Float) -> Symbol
def scale(pat, x)
  r = case x
      when pat then :y
      else :n
      end
  r
end
p gauge(Gauge.new, 1), gauge(HighGauge.new, 7), gauge(HighGauge.new, 2)
p scale(Scale.new, 1.5), scale(HighScale.new, 7.5), scale(HighScale.new, 2.0)
