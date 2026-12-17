# A signature Hash parameter given an ivar holding an empty {}: the
# ivar, and one only an attr_writer names, keep their boxed slots after
# the seeds are judged again.
class Widget
  # @rbs (Hash[String, String] values) -> void
  def initialize(values)
    @kept = values
    values["k"] = "v"
  end

  def kept = @kept
end

class Gadget
  attr_reader :h, :w

  def initialize
    @h = {}
    @w = Widget.new(@h)
  end
end

class Gizmo
  class << self
    attr_writer :enabled
  end

  def self.enabled
    @enabled || false
  end
end

g = Gadget.new
p g.h
p g.w.kept.equal?(g.h)
p Gizmo.enabled
Gizmo.enabled = :on
p Gizmo.enabled
