# A builder's include runs a hook whose super passes `*kw` of an empty keyword
# rest, or whose rescue clause holds a bare super that never runs.
module KwSplat
  def self.append_features(base, **kw) = super(base, *kw)
  def m1 = :m1
end
module OptHash
  def self.append_features(base, o = {}) = super(base, *o)
  def m2 = :m2
end
module DeadRescue
  def self.append_features(base, extra = nil)
    super(base)
  rescue
    super
  end
  def m3 = :m3
end
C = Class.new { include KwSplat; include OptHash; include DeadRescue }
p C.new.m1, C.new.m2, C.new.m3
S = Struct.new(:a) { include KwSplat; include DeadRescue }
p S.new(1).m1, S.new(1).m3
