# spinel: not-cruby -- CRuby raises ArgumentError from Module's hook; spinel raises NotImplementedError, the .expected is authored
# With Hash#to_a undefined, `*{}` passes `{}` itself, so the super gets two arguments. Spinel leaves the hook unrun,
# so the include raises NotImplementedError rather than mix the module in.
class Hash; undef_method :to_a; end
module K
  def self.append_features(base, o = {}) = super(base, *o)
  def m1 = :m1
end
begin
  C = Class.new { include K }
  p C.new.m1
rescue NotImplementedError => e
  puts e.message
end
