# A case that tests the ivar before each branch writes it sees nil on an
# allocated object
class K
  def initialize = @v = 1
  def setup
    case @v
    when nil then @v = 1
    else @v = 2
    end
  end
  def v = @v
end
o = K.allocate
o.setup
p o.v
