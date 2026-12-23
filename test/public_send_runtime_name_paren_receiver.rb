# A send whose name is known only at run time evaluates its receiver once,
# then runs the arm the name picks. A parenthesized receiver is shared by
# every arm, so lowering one arm (a Hash's transform_values! or
# transform_keys!) must leave it as it was for the others.
class Box
  def initialize(v) = @v = v
  def v = @v
end
h = {a: 1, b: 2}
log = []
p (log << 1; h).public_send(Box.new(:select).v) { |x| x == :a }
p (log << 2; h).public_send(Box.new(:transform_values!).v) { |v| v * 10 }
p (log << 3; h).public_send(Box.new(:transform_keys!).v) { |k| k.to_s }
p h, log
g = {a: ("emi".dup; 1)}
p (Object.new; ("emi".dup; g).public_send((Object.new; Box.new(:select)).v) { |x| (Object.new; x) == :a })
