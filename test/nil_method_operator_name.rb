# Beside operators and a method of an Integer's name in a reopened NilClass: an
# operator, a send of a computed name, and a call on an object, each on the
# value that is there and on nil.
class NilClass
  def ==(o) = :nil_eq
  def <=>(o) = [1]
  def num = 1
  def succ = :nil_succ
  def abs = "nil abs"
end

class Pt
  def num = 3
end

def int(i) = i > 0 ? 4 : nil
def float(i) = i > 0 ? 1.5 : nil
def list(i) = i > 0 ? [7] : nil
def point(i) = i > 0 ? Pt.new : nil

[1, 0].each do |i|
  n = int(i)
  l = list(i)
  f = float(i)
  q = point(i)
  p((n == 4), (l == [7]))
  p(f <=> 0.5)
  p n.abs, n.succ
  p q.num
end

class NilClass
  def [](i) = [:n, i]
end

[1, 0].each do |i|
  p int(i)[2], int(i)[600], int(i)[-1]
end
