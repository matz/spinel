# spinel: int64
class K
  attr_reader :v
  def initialize(v) = @v = v
  def hash = @v.hash
  def eql?(o) = o.is_a?(K) && @v == o.v
end
a = [K.new(1), K.new(1), K.new(2)]
p a.to_h { |x| [x, 1] }.size
p a.zip(a).to_h.size
