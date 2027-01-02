# spinel: reject-unsupported: (CallNode `class_eval`)
# A class method of the block reads @civ, which the classes the Class.new
# makes share, so a class_eval block that writes it stays refused.
def mk(n) = (1..n).map { |i| k = Class.new { def self.get = @civ; def v = 1 }; k.class_eval { @civ = i }; k }
p mk(3).map { |k| k.get }
