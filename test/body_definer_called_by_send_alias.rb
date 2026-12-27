# A class method that redefines a method takes effect when it runs, however it is called: through a send of its name, an
# alias of it, or another method. A method that reads the name before that finds the class's own.
class A
  def m = "own m"
  def self.redefine
    define_method(:m) { "new m" }
    nil
  end
end
def show_m = puts(A.new.m)
show_m
A.send(:redefine)
show_m

class B
  def n = "own n"
  def self.redefine_n
    define_method(:n) { "new n" }
    nil
  end
  class << self
    alias change redefine_n
  end
end
def show_n = puts(B.new.n)
show_n
B.change
show_n

# an alias made outside the class's body
class C
  def o = "own o"
  def self.redefine_o
    define_method(:o) { "new o" }
    nil
  end
end
class << C
  alias change_o redefine_o
end
def show_o = puts(C.new.o)
show_o
C.change_o
show_o

# a method that calls the definer, with a later class's definer of the same name
class D
  def q = "own q"
  def self.redefine_q
    define_method(:q) { "new q" }
    nil
  end
  def self.go
    redefine_q
    nil
  end
end
def show_q = puts(D.new.q)
show_q
D.go
show_q
class Later
  def self.redefine_q
    define_method(:other) { 1 }
    nil
  end
end

# a definer in a hook that never fires makes nothing, whatever else is sent to the class
class E
  def r = "own r"
  def self.inherited(k)
    super
    define_method(:r) { "hook r" }
    nil
  end
end
def show_r = puts(E.new.r)
show_r
E.send(:name)
show_r

# a send of an attribute's writer writes, and runs no definer
class W
  class << self
    attr_accessor :v
  end
  def t = "own t"
  def self.redefine_t
    define_method(:t) { "new t" }
    nil
  end
end
def show_t = puts(W.new.t)
show_t
W.send(:v=, 1)
show_t
W.redefine_t
show_t
p W.v

# a hook that fires while its module is included
module Plug
  def level = 1
  def self.included(base)
    super
    define_method(:level) { 2 }
    nil
  end
end
class Q
  include Plug
end
p Q.new.level

# a sibling definer that never runs leaves the ones that do
class G
  def s = "own s"
  def self.never
    define_method(:s) { "never" }
    nil
  end
  def self.bar
    undef_method(:s)
    nil
  end
end
def show_s = puts((G.new.s rescue "none"))
show_s
G.bar
show_s
