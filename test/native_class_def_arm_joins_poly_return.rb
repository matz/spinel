require "stringio"

# A def written in Ruby on a native class (the stringio package's
# StringIO#reopen) is an arm of a boxed dispatch beside a program class's
# own method of the name: the call answers either class, so its type holds
# both (the one-argument form was already boxed; these are the forms the
# general union typed from the program class alone).
class Device
  def reopen(dev = nil) = self
end

class Holder
  def initialize(target) = @target = target
  def restart = @target.reopen
  def invoke(method, *arguments) = @target.send(method, *arguments)
end

io = StringIO.new("abc")
[Holder.new(Device.new), Holder.new(io)].each do |h|
  p h.restart.class
  p h.invoke(:reopen).class
  p h.invoke(:reopen, "xyz").class
end
p io.read
