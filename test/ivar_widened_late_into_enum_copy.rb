# An ivar a String store widens past its Float elements only late, through
# another ivar it may share its Array with, is handed whole to the copies of
# each_with_index, min_by and each_slice the program runs on it.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
  def show = @buf.each_with_index { |x, i| $u = (p [x, i]) }
  def count = @buf.each_with_index.count { |x, i| x.is_a?(Float) || i > 1 }
  def least = @buf.min_by { |x| x.to_s }
  def slices = @buf.each_slice(2).map { |x| x.size }
end
f = F.new
f.foreign(true)
f.show
p $u
p f.count
p f.least
p f.slices
