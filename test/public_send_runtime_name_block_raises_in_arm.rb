# public_send of a name only the run knows, with a block whose value is a call
# its parameter has no method for: every Hash method's arm builds, and the
# block runs only in the one the name picks.
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Object
  def tap2
  end
end
h = {a: 1}
h.public_send(Box.new(:tap2).v) { |x| x[:b] = "s" }
p h
p((h.select { |x| x[:b] = "s" } rescue $!.class))
p((h.reject { |x| x[:b] = "s" } rescue $!.class))
p((h.transform_keys { |x| x[:b] = "s" } rescue $!.message))
p h.public_send(Box.new(:select).v) { |x| x == :a }
p h.public_send(Box.new(:transform_keys).v) { |x| x.to_s }
