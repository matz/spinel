# A class_eval block whose definitions are followed by statements that
# compute its value: the call answers the last statement, run after the
# definitions with self the class

class K
  def self.tag = :k
end
x = K.class_eval do
  def a = 1
  :last
end
p x
p K.new.a
z = K.class_eval do
  def c = 3
  puts "in"
  self
end
p z, K.new.c
def build
  K.class_eval do
    def b = 2
    [tag, name]
  end
end
p build
p K.new.b
module M; end
v = M.module_eval do
  def mm = 3
  self
end
p v
class C; include M; end
p C.new.mm
w = K.class_eval do
  def d = 4
  t = 10
  t + 1
end
p w
p(K.class_eval do
  def e = 5
  instance_methods(false).sort
end)
y = K.class_exec do
  def f = 6
  @civ = 9
  @civ
end
p y, K.instance_variable_get(:@civ)
s = String.class_eval do
  def shout = upcase + "!"
  :done
end
p s, "hi".shout
def mk(v)
  K.class_eval do
    def g = 7
    v * 2
  end
end
p mk(21)
r = [1, 2].map do |i|
  K.class_eval do
    def h = 8
    i + 10
  end
end
p r, K.new.h
n = K.class_eval do
  def k1 = 1
  next 5 if K.new.k1 == 1
  6
end
p n
