# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A direct call to the wrapper reaches the mixin through another accept.
module Stream
  def close_read = close
end

class Acceptor
  def accept
    self.extend(Stream)
  end
end

class Wrapper
  def initialize(socket) = @socket = socket
  def accept = @socket.accept
end

Wrapper.new(Acceptor.new).accept
