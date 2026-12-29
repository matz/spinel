# A builder's include runs a hook that splats an empty keyword rest beside a
# rest, or has a Range default with ends in parentheses.
module RestKw
  def self.append_features(*args, **kw) = super(*args, *kw)
  def m1 = :m1
end
module RangeParen
  def self.append_features(base, extra = (1)..(2)) = super(base)
  def m2 = :m2
end
C = Class.new { include RestKw; include RangeParen }
p C.new.m1, C.new.m2
S = Struct.new(:a) { include RestKw; include RangeParen }
p S.new(1).m1, S.new(1).m2
class D; include RangeParen; end
p D.new.m2
