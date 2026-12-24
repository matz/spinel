# clamp with a Range of objects on a receiver only known at run time: the
# boxed clamp receives the Range itself.
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o.is_a?(V) ? n <=> o.n : nil
  def inspect = "V#{n}"
end
def b(x) = [x, 1][0]
def t(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue StandardError => e
  puts "#{lab} #{e.class}: #{e.message}"
end
t("hi") { b(V.new(5)).clamp(V.new(1)..V.new(3)) }
t("lo") { b(V.new(0)).clamp(V.new(1)..V.new(3)) }
t("in") { b(V.new(2)).clamp(V.new(1)..V.new(3)) }
t("open") { b(V.new(0)).clamp(V.new(1)..) }
t("excl") { b(V.new(3)).clamp(V.new(1)...V.new(2)) }
t("int") { b(7).clamp(1..3) }
t("typed") { V.new(5).clamp(V.new(1)..V.new(3)) }
