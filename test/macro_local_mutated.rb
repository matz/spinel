# A macro changing a local Array in place: `parts << "x"` is a statement the
# compiler does not follow, so it runs as written where the call stands, on
# the Array written there once, and what it leaves in the Array is the run
# time's. The compiler no longer trusts the value after it: the const_set's
# value is the run time's too, not one computed from the Array before the
# change. It was refused ("unsupported send with a runtime method name"),
# which kept the macro from being expanded with the stale Array.
module Consts
  def constant(c)
    parts = ["calc", "box"]
    parts << "x"
    const_set(c, public_send((parts + [c.to_s.downcase]).join("_")))
  end
end
class Calc
  extend Consts
  def self.calc_box_size = 1
  def self.calc_box_x_size = 2
  constant :SIZE
end
p Calc::SIZE
