# An alias of a Kernel function at the top level, in Object or in Kernel
# is the function under a second name, from where the alias runs; a call
# ahead of it raises NoMethodError, as CRuby's does
begin
  say "early"
rescue NoMethodError => e
  p e.name
end
alias say puts
say "a", [1, 2]
alias fmt format
p fmt("%03d|%s", 5, :x)
alias conv Integer
p conv("12"), conv("z", exception: false), conv("ff", 16)
alias boom raise
begin
  boom ArgumentError, "m1"
rescue => e
  p e
end
alias forever loop
n = 0
r = forever { n += 1; break n * 10 if n > 2 }
p r
class Object
  alias_method :grab, :catch
end
module Kernel
  alias toss throw
end
p grab(:t) { toss :t, 9 }
class Talker
  def hi = say("from Talker")
  def num(s) = conv(s, 8)
end
Talker.new.hi
p Talker.new.num("17")
[1, 2].each { |i| say i }
def later = fmt("%.1f", 2.25)
p later
