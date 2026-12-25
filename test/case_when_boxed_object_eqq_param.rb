# `case v when m`, m an object of one of several classes with their own
# ===: each === takes the subject as its argument, which it hands on.
def id(v) = v
id("emi") if ARGV.size > 99
class A
  def ===(x) = "s"
end
class B
  def ===(x) = id(x) == 1
end
class C
  def ===(x) = x.to_s.size > 1
end
def t(m, v) = case v; when m then :hit; else :miss; end
p [A.new, B.new].map { |m| t(m, 2) }
p [A.new, B.new].map { |m| t(m, 1) }
p [B.new, C.new].map { |m| t(m, 10) }
p [B.new, C.new].map { |m| t(m, "ab") }
