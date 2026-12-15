# An alias of a Kernel function at the top level, in Object or in Kernel
# is the function under a second name, from where the alias runs; a call
# ahead of it raises NoMethodError, as CRuby's does
begin
  say "early"
rescue NoMethodError => e
  p e.name
end
p respond_to?(:say, true)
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
# respond_to? and send name the alias as the function's other name
p respond_to?(:say, true), respond_to?(:say), 5.respond_to?(:say, true)
send(:say, "via send")
class Talker
  def sent = __send__(:fmt, "%d!", 4)
end
p Talker.new.sent
# ...and in a class body, the class's instance methods have it
class Shouter
  def early = yell("early")
  attr_reader :n
  alias yell puts
  alias_method :fm2, :format
  def go = yell("shout")
  def each_twice = [1, 2].each { |i| yell i }
  def two = fm2("%02d", 2)
  def self.cls = (yell("cls") rescue p($!.class))
end
Shouter.new.early
Shouter.new.go
Shouter.new.each_twice
p Shouter.new.two
Shouter.cls
class Shouter
  def again = yell("reopened")
end
Shouter.new.again
class Plain
  def x = (yell("plain") rescue p($!.class))
end
Plain.new.x
class Busy
  def e = shout("e")
  p((Busy.new.e rescue $!.class))
  alias shout puts
  def f = shout("f")
end
Busy.new.f
