# `remove_const` of a literal name whose constant one class or module writes.
module M
  K = 1
  S = "str" + "x"
  L = [1, 2]
end
X = :sym
p M::K, M.constants.sort, defined?(M::K), M.const_defined?(:K)
p M.send(:remove_const, :K)
p defined?(M::K), M.const_defined?(:K), M.constants.sort, M.constants.include?(:K)
begin; M::K; rescue NameError => e; p e.message, e.name; end
begin; M.send(:remove_const, :K); rescue NameError => e; p e.message, e.name; end
M::K = 2
p M::K, defined?(M::K), M.constants.sort
module M
  p remove_const(:S)
  p self.send(:remove_const, "L").size
  p defined?(S), defined?(L)
  begin; S; rescue NameError => e; p e.message, e.name; end
end
p Object.send(:remove_const, :X)
p defined?(X), Object.const_defined?(:X)
begin; X; rescue NameError => e; p e.message, e.name; end
M.const_set(:W, 5)
p M::W, M.__send__(:remove_const, :W), defined?(M::W)
def read = defined?(M::K) ? M::K : :none
p read
M.send(:remove_const, :K)
p read
M.const_set(:K, 9)
p read, M.const_get(:K)
module F; V = 1; end
F.freeze
r = (F.send(:remove_const, :V) rescue $!.message)
p r, F::V
module N; U = 1; class << self; def drop = remove_const(:U); end; end
p N.drop, defined?(N::U), N.const_defined?(:U)

# `def M.x` and `class << M` run with self = M, wherever they stand
module Far; WF = 1; RF = 2; end
module Near
  def Far.drop = remove_const(:WF)
  class << Far
    def cut = remove_const(:RF)
  end
end
p Far.drop, defined?(Far::WF), Far.cut, defined?(Far::RF)

# a frozen Object keeps its constant
TOP_KEPT = 1
Object.freeze
begin
  Object.send(:remove_const, :TOP_KEPT)
rescue => e
  puts e.class, e.message
end
p TOP_KEPT
