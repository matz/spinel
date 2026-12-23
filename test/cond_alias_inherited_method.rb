# `alias o m` under a condition the run decides, for a method the class
# inherits: the alias takes effect where the branch runs.
class P
  def m = 1
  def k(x) = x * 2
end
class D < P
  if ARGV.empty? then alias o m end
end
p D.new.o
class E < P
  alias kk k if ARGV.empty?
end
p E.new.kk(4)
class F < P
  alias ff m if ARGV.size > 5
end
begin
  F.new.ff
rescue NoMethodError => e
  p e.message
end
p F.new.m
