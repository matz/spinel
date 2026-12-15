# A virtual call through the base method passes the same String to either arm.
class Sink
  def deliver(value)
    accept(value)
  end

  def accept(value)
    value
  end
end
class OtherSink < Sink
  def accept(value)
    value
  end
end
s = +"a"
a = Sink.new.deliver(s)
b = OtherSink.new.deliver(s)
a << "!"
b << "?"
p a.equal?(b), s
