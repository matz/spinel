# A class method of a program class includes a module the caller passes,
# and the module holds only constants. CRuby gives K::X and include?
# true; Spinel skipped the call, so K::X raised NameError: refused now.
module Cs; X = 5; end
class K
  def self.setup(m) = include(m)
end
K.setup(Cs)
p K::X
p K.include?(Cs)
