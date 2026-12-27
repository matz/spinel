# Class.new and Module.new called on a value that holds Class or Module.
class Base; def base = 7; end
class Own; def self.new(*a) = [:own, a]; end

def make(k) = k.new
def make_of(k) = k.new(Base)
def make_def(k) = k.new { def hi = 3 }
def make_attr(k) = k.new(Base) { attr_accessor :r; def initialize(r) = @r = r }
def make_mixed(k) = k.new { include Comparable; def self.w = 5; def <=>(o) = 0 }

a, b = make_of(Class), make_of(Class)
p a.new.base, a.superclass, a.name, a == b, a.equal?(a)
p make(Class).class, make(Class).superclass, make(Module).class, make(String), make(Own), make_of(Own)
p make_def(Class).new.hi, make_attr(Class).new(4).r, make_attr(Class).new(4).base
p make_mixed(Class).w
p make_def([Module, 1][0]).class

# a block that is no class body runs as the call's block
class Runs; def self.new = yield; end
def run(k, z) = k.new { z + 1 }
p run(Runs, 4)

# one written count
def count(k) = k.new(3)
p count([Array, Class][0])

# a constant that holds the builtin
Kind = Class
Named = Kind.new(StandardError) { def message = "named" }
begin
  raise Named
rescue Named => e
  p e.message, e.class
end
