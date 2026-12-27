# A method body redefines a method, and a class opened later has a body that defines the same name. A method that reads
# the name before the first body runs finds the class's own method, as CRuby does, whichever definer the bodies use.
class A
  def m = "own"
  def self.redefine = define_method(:m) { "new" }
end

class B
  def n = "own"
  def self.redefine
    def n = "new"
  end
end

class C0
  def o = "above"
end

class C < C0
  def o = "own"
  def self.drop = remove_method(:o)
end

class D
  def q = "own"
  def other = "other"
  def self.rename = alias_method(:q, :other)
end

class E
  def r = "own"
  def self.bar = undef_method(:r)
end

def show
  puts [A.new.m, B.new.n, C.new.o, D.new.q, (E.new.r rescue "none")].join(" ")
end

show
A.redefine
show
B.redefine
show
C.drop
show
D.rename
show
E.bar
show

class Later
  def self.redefine
    define_method(:m) { "later m" }
    define_method(:n) { "later n" }
    define_method(:o) { "later o" }
    define_method(:q) { "later q" }
    define_method(:r) { "later r" }
  end
end

class Below < Later
end

p Later.new.respond_to?(:m)
Later.redefine
puts [Later.new.m, Below.new.n, Below.new.o, Later.new.q, Below.new.r].join(" ")
show

# a later class whose body never runs, and one that defines the name itself
class F
  def s = "own"
  def self.redefine = define_method(:s) { "new" }
end

def read = puts(F.new.s)
read
2.times { F.redefine }
read

class Never
  def self.redefine = define_method(:s) { "never" }
end

class Own
  def s = "its own"
  def self.redefine = define_method(:s) { "its new" }
end
puts Own.new.s
Own.redefine
puts Own.new.s
read
