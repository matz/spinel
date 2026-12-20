# A class that includes, under a condition the run decides, a module
# holding a constant its superclass holds too: once the include has run,
# the module's constant is found first, through the path, const_get, a
# subclass and a bare read in the class's methods.
module A2; Y = :a2; end
module A0; Z = "a0"; end
module A3; include A0; end
class Base; Y = :base; Z = "base"; end

class J < Base
  include A2 if ARGV.empty?
  def self.y = Y
  def y = Y
end
class K < J; end

class L < Base
  (!ARGV.any? ? (include A3) : nil)
end

class M < Base
  include A2 if ARGV.size > 5
end

class N < Base
  Y = :n
  include A2 if ARGV.empty?
end

p J::Y, J.const_get(:Y), K::Y, K.const_get(:Y)
p J.y, J.new.y
s = L::Z
p s, s.upcase, L.const_get(:Z)
p M::Y, M.const_get(:Y)
p N::Y
