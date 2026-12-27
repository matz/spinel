class A
  def m = 1
end
a = A.new
s = 0
3.times { s += a.m }
ARGV.each { |v| class A; def m = 2; end }
p a.m, s

class B
  def m = :one
end
[].each { class B; def m = :two; end }
p B.new.m

class C
  def m = :one
end
ARGV.each { C.class_eval { def m = :two } }
p C.new.m

class D
  def m = :one
end
2.times { class D; def m = :two; end }
p D.new.m
