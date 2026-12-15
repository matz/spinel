# A run-time name of a Kernel function's alias, and its explicit receiver
alias say puts
n = [:say, :other][ARGV.size]
send(n, "dyn")
p respond_to?(n, true), respond_to?(n)
s = ["say", "x"][ARGV.size]
__send__(s, "str")
p respond_to?(s, true)
m = [:puts, :say][ARGV.size]
send(m, "plain")
send("say", "lit")
begin
  1.public_send(:say, "x")
rescue NoMethodError => e
  puts e.message
end
begin
  1.say("x")
rescue NoMethodError => e
  puts e.message
end
p 1.respond_to?(:say, true), 1.send(:say, "via1")
class Holder
  def run(name) = send(name, "in Holder")
  def asks(name) = respond_to?(name, true)
end
Holder.new.run([:say][0])
p Holder.new.asks(["say"][0])
begin; public_send(:say, "x"); rescue NoMethodError => e; p e.message, e.name, e.receiver; end
class PsFoo; def go = public_send(:say, 1); end
begin; PsFoo.new.go; rescue NoMethodError => e; p e.message; end
begin; self.public_send(:say); rescue NoMethodError => e; p e.message; end
class SendD
  alias say puts
end
nm3 = ["say", "x"][ARGV.size].to_sym
SendD.new.send(nm3, "dyn")
class SOther
  def say(x) = puts("other #{x}")
end
class SubD < SendD
  def say(x) = puts("subd #{x}")
end
[SendD.new, SOther.new, SubD.new].each { |o| o.send(:say, "each") }
[SendD.new, SubD.new].each { |o| o.__send__(nm3, "dyn each") }
