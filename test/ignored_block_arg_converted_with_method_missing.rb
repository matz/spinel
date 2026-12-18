# A `&c` a builtin reader leaves unused (first) on a value that may be an
# Array or a String, in a program with a method_missing: c is still
# converted ahead of the call, an Integer raising TypeError, and a Proc or
# nil passing.
class D
  def method_missing(m, *a, &b) = [:mm, m]
end
o = [[4, 5, 6], "s"][ARGV.size]
c = ARGV.size > 5 ? proc { } : 5
begin
  p o.first(1, &c)
rescue TypeError => e
  p e.message
end
begin
  p o.first(2, &c)
rescue TypeError => e
  p e.message
end
d = ARGV.size > 5 ? 5 : proc { |x| x }
p o.first(2, &d)
p o.first(1, &d)
p D.new.zz
