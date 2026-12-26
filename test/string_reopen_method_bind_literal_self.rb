# A String reopening's method bound to a String (a literal, a local, a
# value the run picks) runs on that String, as its own call does.
class String
  def shout = upcase + "!"
  def bang = concat("!")
  def me = self
end
class BindStr < String; end

p String.instance_method(:shout).bind("z").call
s = +"ab"
m = String.instance_method(:bang).bind(s)
m.call
p s
p m.receiver.equal?(s)
p String.instance_method(:shout).bind(s).call
t = ARGV.size > 5 ? "q" : "r"
p String.instance_method(:shout).bind(t).call
p String.instance_method(:shout).bind_call("k")
p String.instance_method(:shout).bind("z").receiver
p String.instance_method(:me).bind("q").call
b = String.instance_method(:me).bind(BindStr.new("w"))
p b.receiver.class
p b.call.class
