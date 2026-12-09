# A method that calls one reading the ivar before writing it shows the
# allocated object's unset ivar as nil
class K
  def initialize = @flag = false
  def peek = p(@flag)
  def finish
    peek
    @flag = true
  end
  def flag = @flag
end
o = K.allocate
o.finish
p o.flag
