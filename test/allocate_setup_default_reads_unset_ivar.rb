# An omitted argument's default that reads the ivar sees nil on an
# allocated object
class K
  def initialize = @flag = false
  def finish(old = @flag)
    @flag = true
    p old
  end
  def flag = @flag
end
o = K.allocate
o.finish
p o.flag
