# A module that `class Object; prepend N; end` puts in front of Kernel's functions answers only once that body has run:
# a call or a super before it reaches Kernel's own, which stays private
module Loud
  def puts(*a) = super("loud", *a)
  def format(*a) = "loud " + super
  def rand(*a) = :loud
  def to_s = "loud"
  def zed = :loud
end

class A
  def puts(*a) = super("a", *a)
  def go = puts("b")
  def format(*a) = super
  def to_s = super
  def zed = super
end
class B
  def go = puts("c")
  def roll = rand(1)
  def text = format("%03d", 7)
end
def main_text = format("%02d", 5)
def outside(x) = x.format("%d", 1)

def show
  A.new.go
  B.new.go
  p A.new.format("%d", 1), B.new.text, B.new.roll, main_text
  p A.new.to_s == "loud", (A.new.zed rescue :none)
  p((outside(5) rescue :private), (outside("s") rescue :private))
end
show
puts "between"
class Object; prepend Loud; end
puts "after"
show
