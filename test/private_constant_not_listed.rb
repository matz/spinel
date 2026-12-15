class K
  module G
    def self.x = 1
  end
  A = 1
  B = 2
  C = 3
  private_constant :G, :B
  private_constant :C
  public_constant :C
  def self.y = G.x + B
end
class L < K
  D = 4
end
module M
  X = 1
  Y = 2
  private_constant "Y"
end
class N
  include M
end
p K.constants.sort
p K.constants(false).sort
p L.constants.sort
p M.constants
p N.constants
p K.y
k = [K, L][ARGV.size]
p k.constants.sort
require "set"
p Set.constants.include?(:RecursionGuard)
p defined?(Set::RecursionGuard)
begin
  p Set::RecursionGuard
rescue NameError => e
  p e.class
end
s = Set[1, 2]
s.add(s)
p s == s
p s.inspect.size > 0
t = Set[Set[1], Set[2]]
p t.flatten
p Set[1,2].hash == Set[2,1].hash
