# A constant a Class value does not hold goes to the const_missing of the
# class the value is, or of the nearest class above it that has one, as in
# CRuby: `v::NAME` and `v.const_get(name)` with a name known at run time.
# A value whose class has none raises NameError, and a builtin's own
# constant is found ahead of const_missing.
class Base
  def self.const_missing(n) = "base #{n}"
end
class Sub < Base
  def self.const_missing(n) = "sub #{n}"
end
class Mid < Base; end
module Lazy
  def self.const_missing(n) = "lazy #{n}"
end
def Float.const_missing(n) = "float #{n}"
i = ARGV.size
vs = [Lazy, Sub, Mid, Base, Integer, Float]
vs.each do |v|
  w = vs[vs.index(v) + i]
  begin
    p [v, w::FOO]
  rescue NameError => e
    p [v, e.message]
  end
  n = [:BAR, :X][i]
  begin
    p [v, w.const_get(n)]
  rescue NameError => e
    p [v, e.message]
  end
end
d = [:DIG, :X][i]
p [Float, Lazy][i]::EPSILON
p [Float, Lazy][i].const_get(d)
z = [:BAZ][i]
p Lazy.const_get(z), Sub.const_get(z), Float.const_get(z)
