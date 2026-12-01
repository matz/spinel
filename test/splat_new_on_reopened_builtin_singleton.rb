# A program's own `new` still answers a splat call of `new` that reaches
# it: a module's bare read of its sibling shadow, a builtin's reopened
# singleton, a class read through a constant alias. Only a class method of
# some other class or module is passed over.
module Shadows
  module Random
    def self.new(*args) = [:shadow, args]
  end

  module Other
    def self.mk(*args) = Random.new(*args)
  end
end

class << Random
  def new(*args) = [:singleton, args.size]
end

class Foo
  def self.new(*args) = [:foo, args]
end
Alias = Foo

def rn(*args) = Random.new(*args)
def root_rn(*args) = ::Random.new(*args)
def mk(*args) = Alias.new(*args)

p rn(1, 2, 3)
p rn
p root_rn(4, 5)
p mk(1, 2, 3)
p mk
p Shadows::Random.new(7)
p Shadows::Other.mk(1, 2)
p Shadows::Other.mk
