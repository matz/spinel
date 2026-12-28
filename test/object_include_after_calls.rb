# A module the top level includes, or `class Object; include N; end` does, answers only once the include has run: a call
# or a super ahead of it reaches Kernel's function, which stays private, or finds no method
module N
  def puts(*a) = super("n", *a)
  def format(*a) = "n " + super
  def rand(*a) = :n
  def zed(*a) = :zed
end
class A
  def format(*a) = super
  def zed(*a) = super
  def text = format("%02d", 5)
end
class B
  def text = format("%03d", 7)
  def go = puts("c")
  def roll = rand(1)
end
def main_text = format("%d", 1)
def zed_at = (zed(1) rescue $!.class)
def outside(x) = x.format("%d", 1)
def asks(x) = [x.respond_to?(:rand), x.respond_to?(:rand, true), x.respond_to?(:format), x.respond_to?(:zed)]

def show
  B.new.go
  p A.new.text, A.new.format("%d", 3), B.new.text, B.new.roll, main_text, zed_at
  p((A.new.zed rescue $!.class), (outside(1) rescue $!.class), (outside("s") rescue $!.class))
  p asks(1), asks("s"), asks(nil), asks(A.new)
end

p((zed(1) rescue $!.class))
show
include N
puts "included"
p zed(1)
show

# the same from a body that reopens Object, for a module of its own
module M
  def sprintf(*a) = "m " + super
  def yod = :yod
end
class C
  def text = sprintf("%d", 4)
end
def yods(x) = (x.yod rescue $!.class)
p C.new.text, yods(1), yods(C.new)
class Object; include M; end
p C.new.text, yods(1), yods(C.new)
