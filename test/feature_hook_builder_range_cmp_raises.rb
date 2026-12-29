# spinel: not-cruby -- CRuby runs the hook; spinel raises NotImplementedError, the .expected is authored
# A Range of Floats calls `<=>`, which this program defines: a hook with such a default makes the include raise.
$log = []
class Float
  def <=>(o) = ($log << :cmp; 0)
end
module RangeCmp
  def self.append_features(base, extra = 1.0..2.0); super(base); end
  def a = :a
end
begin
  K1 = Class.new { include RangeCmp }
rescue NotImplementedError => e
  puts e.message
end
