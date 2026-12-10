# An initialize under a run-time condition in a Class.new block: when the
# branch does not run, C.new runs BasicObject's initialize (nil, and
# ArgumentError for C.new(1)); when it does run, C.new runs the conditional
# initialize.
C = Class.new do
  def initialize(x) = (@x = x) if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def x = @x
end
p C.new.x
