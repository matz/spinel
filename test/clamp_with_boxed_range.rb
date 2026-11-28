# clamp with a Range held in a local the program also writes another value
# (so the Range is known at run time only): the ends are read there, as for
# a typed Range; a value that is no Range is CRuby's TypeError. The call
# raised NoMethodError on the receiver.
r = "a".."c"
r = 5 if ARGV.size > 99
p "m".clamp(r)
p "b".clamp(r)
ir = 1..3
ir = "x" if ARGV.size > 99
p 7.clamp(ir)
p 0.clamp(ir)
begin
  "m".clamp(r.begin)
rescue TypeError => e
  p e.message
end
