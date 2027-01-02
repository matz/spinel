# class_eval and its kin with a block on a class or module made by
# Class.new or Module.new: directly, through a method, or as a parameter.
class P
  def self.hi = 9
  def z = 1
end
module M; end

def size_of(x) = Module.new.module_eval { x.size }
def size_by_exec(x, n) = Module.new.module_exec(n) { |k| x.size + k }
def size_in_class(x) = Class.new.class_eval { x.size }
def made = Module.new
def size_in_made(x) = made.module_eval { x.size }
def size_on(m, x) = m.module_eval { x.size }

p size_of("ab"), size_by_exec("ab", 3), size_in_class("abc"), size_in_made("abcd")
p size_on(Module.new, "ab"), size_on(P, "abc")
p((size_on(1, "a") rescue $!.message))

# self is the module, a new one each time, and the locals are the method's
def self_of = Module.new.module_eval { self }
a = self_of
b = self_of
p a.class, a.equal?(b), a.name
def sum_of(x)
  Module.new.module_eval do
    y = x + 1
    return y * 2 if y > 5
    [1, 2].map { |i| i + y }
  end
end
p sum_of(1), sum_of(7)

class Reader
  def initialize = @x = 4
  def go = Module.new.module_eval { [@x, self.class] }
  def x = @x
end
r = Reader.new
p r.go, r.x

# each class keeps the instance variables set on it
def family = Class.new(P) { def q = 1 }
def set(k, v) = k.class_eval { @v = v }
def get(k) = k.class_eval { @v }
k = family
l = family
set(k, 1)
set(l, 2)
p get(k), get(l), k.class_eval { hi }, k.new.q

# a block that changes the class, never run, does not stop the build
def mix(k) = k.class_eval { include M }
mix([k, 1][0]) if ARGV.size > 5
p :end
