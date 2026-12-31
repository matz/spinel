# Module#constants lists no name for a Class.new or Module.new that no constant holds.
module M
  class Base; end
  X = [Class.new(Base)]
  Y = [Module.new]
  Z = [Struct.new(:a)]
end
p M.constants.sort
module N
  class Base; end
  def self.mk = Class.new(Base) { def hi = 1 }
  W = mk
end
v = [N, 1][ARGV.size]
p N.constants.sort, v.constants.sort, N::W.new.hi
