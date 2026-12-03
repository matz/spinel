# defined?(M.m::B): a scoped constant whose scope is a call on a constant
# (a singleton method answering the module or class that holds B).
module M
  def self.m = M
  class B; end
end
p M.m::B
p defined?(M.m::B)
p defined?(M.m::Nope)
class K
  def self.k = K
  C = 1
end
p defined?(K.k::C)
p defined?(K.k::Nope)
module N
  module O
    def self.o = N
    X = 2
  end
end
p defined?(N::O.o::O)
p defined?(N::O.o::X)
def top = M
p defined?(top::B)
module P
  def self.bad = raise("x")
  def self.one = 1
end
p defined?(P.bad::B)
p defined?(P.one::B)
p defined?(P.nope::B)

# a scope whose constant is missing is not run: the whole defined? is nil
module UndefScopeSpecs
  class Basic; end
  def self.scope = UndefScopeSpecs
end
p defined?(MissingScope::UndefScopeSpecs.scope::Basic)
p defined?(UndefScopeSpecs.scope::Basic)
