# A def in an iterator's block that may run no time (its receiver's
# elements are not known) may not have run by a later call; a def that a
# multiple assignment's later value makes is not there for its earlier
# value.
class K
  def m = 0
  ARGV.each { def m = 5 }
end
p K.new.m
class K; def m = 2; end
p K.new.m

class L
  def m = 0
  ARGV.size.times { def m = :t }
end
a, z, d = L.new.m, (class L; def m = 2; end; 0), L.new.m
p [a, z, d]

class N
  def m = 0
end
b, e = N.new.m, (class N; def m = 3; end; N.new.m)
p [b, e]

class P
  def m = 0
  [1, 2].each { def m = 4 }
end
p P.new.m
class P; def m = 6; end
p P.new.m
