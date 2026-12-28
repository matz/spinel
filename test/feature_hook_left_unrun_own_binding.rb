# spinel: not-cruby -- CRuby runs the hook below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A program that defines its own `binding` may run it from a feature hook: the hook left unrun raises
$log = []
module F
  def self.binding = ($log << :bind)
  def self.append_features(base)
    binding
    begin
      super
    rescue TypeError
    end
  end
  def f = :f
end
begin
  class A; include F; end
rescue NotImplementedError => e
  puts e.message
end
p $log
