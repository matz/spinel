# A parameter bound from an ivar made the general Array after the fixpoint
# takes the general Array too: bound as an Array[Float], the ivar's Array
# was converted into it and the String an alias pushed raised TypeError.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def walk(pr) = (pr[0] = 0.5; 0)
  def run = walk(@buf)
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
  def show = p(@buf)
end
f = F.new
f.foreign(true)
f.run
f.show
