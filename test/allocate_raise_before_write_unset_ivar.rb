# A raise before the write leaves the allocated object's ivar unset for a
# rescue that reads it
class K
  def initialize = @flag = false
  def finish
    raise "boom"
    @flag = true
  end
  def flag = @flag
end
o = nil
begin
  o = K.allocate
  o.finish
rescue RuntimeError
  p o.flag
end
