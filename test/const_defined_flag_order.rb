require "socket"

class Holder
  VALUE = 1
end

def inherit
  p :flag
  false
end

begin
  p Holder.const_defined?(:bad, inherit)
rescue NameError => error
  p error.message
end

def explode
  raise "flag failed"
end

begin
  p Holder.const_defined?("bad", explode)
rescue => error
  p error.message
end

p Holder.const_defined?(:VALUE, inherit)
p Socket.const_defined?(:SOL_SOCKET, inherit)
p Socket.const_defined?(:NO_SUCH_CONSTANT, inherit)

class SocketName
  def to_str
    p :convert
    "SOL_SOCKET"
  end
end

p Socket.const_defined?(SocketName.new)
p Socket.const_defined?(SocketName.new, inherit)
begin
  p Socket.const_defined?(nil)
rescue TypeError => error
  p error.message
end

class InvalidSocketName
  def to_str
    p :convert
    "SOL_SOCKET\0bad"
  end
end

begin
  Socket.const_defined?(InvalidSocketName.new, inherit)
  raise "accepted a constant name containing NUL"
rescue NameError => error
  p error.message == "wrong constant name SOL_SOCKET\0bad"
end
begin
  Socket.const_defined?("Socket::SOL_SOCKET\0bad")
  raise "accepted a constant name containing NUL"
rescue NameError => error
  p error.message == "wrong constant name SOL_SOCKET\0bad"
end
begin
  Socket.const_defined?(:"SOL_SOCKET\0bad")
  raise "accepted a constant name containing NUL"
rescue NameError => error
  p error.message == "wrong constant name SOL_SOCKET\0bad"
end

class MalformedSocketName
  def to_str
    p :convert
    "A\xFF"
  end
end

begin
  Socket.const_defined?(MalformedSocketName.new, inherit)
  raise "accepted malformed UTF-8"
rescue EncodingError => error
  p error.message
end
