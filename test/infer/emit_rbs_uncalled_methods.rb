# --emit-rbs and --emit-types list a method nothing calls: an instance
# method and a top-level def, as they list a class method nothing calls.
class Gauge
  def initialize(v) = @v = v
  def level = @v
  def unused_reset = 0
  def unused_scale(f) = f * 2
  def self.unused_build = 1
end
def unused_helper(x) = x
p Gauge.new(3).level
