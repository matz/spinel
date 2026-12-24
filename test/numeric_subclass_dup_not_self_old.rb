class Money < Numeric
  def initialize(v); @v = v; end
  def <=>(o) = 0
  def to_f = @v.to_f
  def to_i = @v.to_i
end
c = Money.new(2)
p c.dup.equal?(c)
p c.clone.equal?(c)
