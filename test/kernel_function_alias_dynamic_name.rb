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
