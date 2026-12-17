# `alias n m` under an if or unless the run decides takes effect when the
# branch runs, as the method m is at that point, in a class, at the top
# level and in a reopened builtin.
class A
  def m = 1
  alias n m if ARGV.empty?
end
p A.new.n
class B
  def m(x) = x * 2
  if ARGV.empty?
    alias n m
  end
  def k = n(4)
  def m(x) = x * 3
end
p B.new.k, B.new.m(4)
class C
  def m = 3
  alias n m unless ARGV.empty?
end
begin
  C.new.n
rescue NoMethodError => e
  p e.message
end
def tm = 7
alias tn tm if ARGV.empty?
p tn
class Numeric
  def days = self * 86400
  alias day days if ARGV.size < 100
end
p 1.day
