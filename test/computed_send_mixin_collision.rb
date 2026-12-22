# A header string and an unrelated receiver's method share the spelling
# of a method that only a computed send could reach.
module Stream
  def close_read = close
end

class Acceptor
  def accept
    self.extend(Stream)
  end
end

class Listener
  def accept = :connected
  def read(value) = value
end

class Dispatch
  def initialize(key) = @key = key
  def callback
    lambda { |target, value| target.send(@key, value) }
  end
end

class Wrapper
  def initialize(socket) = @socket = socket
  def accept = @socket.accept
end

Wrapper.new(Acceptor.new)
listener = Listener.new
p listener.accept
p Dispatch.new([:re, :ad].join.to_sym).callback.call(listener, "accept")
