# spinel: not-cruby -- CRuby runs the hooks below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A program that may freeze a class: in a block of Class.new, Module's append_features then raises FrozenError,
# which a rescue in the module's own hook may take. Spinel leaves the hook unrun, so such a hook raises
# NotImplementedError. A hook with no rescue still lets the mixin go on.
# A frozen class: Module's hook raises FrozenError
module Fz
  def self.append_features(b)
    begin
      super
    rescue FrozenError
      puts "frozen"
    end
  end
end
begin
  C12 = Class.new { freeze; include Fz }
rescue NotImplementedError => e
  puts e.message
end
module Pl
  def self.append_features(b) = super
  def pl = :pl
end
C13 = Class.new { include Pl }
p C13.new.pl
