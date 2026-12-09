# A method that returns before its ivar write leaves an allocated object's
# ivar unset: it reads nil
class K
  def initialize = @v = 1
  def setup(skip)
    return if skip
    @v = 7
  end
  def v = @v
end
o = K.allocate
o.setup(true)
p o.v
q = K.allocate
q.setup(false)
p q.v
