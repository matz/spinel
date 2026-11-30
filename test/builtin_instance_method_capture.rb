# Klass.instance_method(:sym) on a builtin class whose instance method no
# program def compiles (IO#close, a name no BAI row covers) used to warn and
# raise NotImplementedError: the builtin has no scope to capture, so the
# lookup found nothing to bind. A top-level __bam_ forwarder stands for it,
# the same shape a builtin receiver's method(:sym) takes, unbound.
u = IO.instance_method(:close)
p u.class
p u.name
p u.owner
p u.arity
p u == IO.instance_method(:close)
p IO.instance_method(:is_a?).owner
p File.instance_method(:close).owner
p String.instance_method(:upcase).owner
p String.instance_method(:upcase).arity
begin
  IO.instance_method(:nosuch)
rescue NameError => e
  puts "#{e.class}: #{e.message.include?("nosuch")}"
end
begin
  u.call
rescue NoMethodError => e
  puts "#{e.class}: #{e.message.include?("call")}"
end
class S2 < String; end
b = String.instance_method(:upcase).bind(S2.new("ab"))
p b.class
p b.name
p b.owner
p b.arity
p b.call
p b.unbind == String.instance_method(:upcase)
p b == "ab".method(:upcase)
# the bind itself refuses a receiver the owner does not cover, as CRuby's
# TypeError at bind does, whether or not the Method is ever called
begin
  String.instance_method(:upcase).bind(3)
rescue TypeError
  puts "TypeError-int"
end
begin
  IO.instance_method(:close).bind([])
rescue TypeError
  puts "TypeError-ary"
end
# a builtin-receiver wrapper carries its self through the Method's slot:
# an object (IO), the string object's face (String), and a poly holder
# (Array) each bind and call
r, w = IO.pipe
p IO.instance_method(:close).bind(w).call
p w.closed?
r.close
r2, w2 = IO.pipe
p IO.instance_method(:close).bind_call(w2)
p w2.closed?
r2.close
p String.instance_method(:upcase).bind_call("ok")
p Array.instance_method(:size).bind([1, 2, 3]).call
p Integer.instance_method(:succ).bind(41).call
# a receiver the compiler cannot prove is or is not an instance of the owner
# is checked when bind runs: a String where an Array was asked for raises
# CRuby's TypeError, an Array binds and calls, and a plain Object is never a
# String
v = [[1, 2], "abc"][ARGV.length + 1]
begin
  Array.instance_method(:size).bind(v)
  puts "accepted"
rescue TypeError
  puts "TypeError-mixed"
end
va = [[1, 2], "abc"][ARGV.length]
p Array.instance_method(:size).bind(va).call
begin
  String.instance_method(:upcase).bind(Object.new)
  puts "accepted"
rescue TypeError
  puts "TypeError-object"
end
# the block a bound Method is called with reaches the builtin: each yields,
# fetch answers the block's value for a missing key, a &proc forwards the
# same way, the block's side effect and the call's return keep, and
# bind_call hands its block on too
seen = []
p Array.instance_method(:each).bind([1, 2]).call { |x| seen << x }
p seen
h = { a: 1 }
p Hash.instance_method(:fetch).bind(h).call(:a)
p Hash.instance_method(:fetch).bind(h).call(:b, 2)
p Hash.instance_method(:fetch).bind(h).call(:c) { 3 }
pr = proc { |x| seen << (x * 10) }
p Array.instance_method(:each).bind([4]).call(&pr)
p seen
p Array.instance_method(:each).bind([5]).call
p String.instance_method(:each_line).bind_call("a\nb") { |l| seen << l }
p seen
# a module's UnboundMethod binds any receiver (CRuby checks instances only
# against a class owner): Kernel#is_a? on an Integer, Kernel#class on an
# object under BasicObject
p Kernel.instance_method(:is_a?).bind(3).call(Integer)
class Bare < BasicObject
end
p Kernel.instance_method(:class).bind(Bare.new).call
# an UnboundMethod keeps the implementation it captured: reopening the
# owner afterwards does not retarget it (runs last: it changes String#upcase
# for the rest of the program)
u2 = String.instance_method(:upcase)
class String
  def upcase = "OVERRIDE"
end
p u2.bind("ab").call
