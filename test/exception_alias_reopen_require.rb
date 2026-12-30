# Cross-file temporal ordering of builtin alias writes and class reopenings
# across require_relative boundaries.
class S1
  def initialize(x) = (@x = x)
  def x = @x
end
o1 = S1.new(10)
require_relative "exception_alias_reopen_require/rebind_after_main"

require_relative "exception_alias_reopen_require/def_s2"
o2 = S2.new(20)
require_relative "exception_alias_reopen_require/rebind_s2"

require_relative "exception_alias_reopen_require/alias_s3"
class S3
  def y3 = @y3
  def set_y3(v) = (@y3 = v)
end

require_relative "exception_alias_reopen_require/nested_outer"

p o1.x
p o2.x

ae = ArgumentError.new("ae")
ae.set_y1(101)
ae.set_y2(102)
p [ae.message, ae.y1, ae.y2]

ke = KeyError.new("ke")
ke.set_y3(103)
p [ke.message, ke.y3]

te = TypeError.new("te")
te.set_y4(104)
p [te.message, te.y4]
