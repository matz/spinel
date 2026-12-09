# A program's own fail returns, so a method ending in it writes nothing:
# the allocated object's ivar reads nil
class K
  def initialize = @v = 3
  def setup
    fail "x"
  end
  def fail(m) = nil
  def v = @v
end
o = K.allocate
o.setup
p o.v
p K.new.v
