require 'socket'
class BasicSocket
  protected def probe
    yield 7
  end
  def direct
    self.probe { |n| n }
  end
  def invoke
    self.public_send(:probe) { |n| n }
  end
end
s = TCPServer.new('127.0.0.1', 0)
p s.direct
begin
  p s.invoke
rescue NoMethodError
  p :protected
end
s.close
