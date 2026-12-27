# An attr_reader in a subclass of Module can make the maker: a module body
# whose self is that class's instance calls it, so the literal stays as
# written and the stored lambda runs.
class Mod < Module
  attr_reader :proc
  alias lambda proc
  def initialize = (super; @proc = -> { :own })
end
M = Mod.new
module M
  lambda { private }[]
  def f = 1
end
p M.public_method_defined?(:f)
# The same with Refinement, a builtin subclass of Module.
class Ref < Refinement
  attr_reader :proc
  alias lambda proc
  def initialize = (super; @proc = -> { :own })
end
R = Ref.new
module R
  lambda { private }[]
  def f = 1
end
p R.public_method_defined?(:f)
