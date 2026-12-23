# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A super in a subclass of the wrapper reaches the mixin through the wrapper.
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

class Sub < Wrapper
  def accept = super
end

class Dispatch
  def initialize(key) = @key = key
  def call(target, value) = target.send(@key, value)
end

class Listener
  def read(value) = value
end

Sub.new(Acceptor.new).accept
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
