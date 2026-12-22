# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# The wrapper is in a builtin class written as a path.
module Stream
  def close_read = :cr
end
class Acceptor
  def accept = extend(Stream)
end
class Listener
  def read(value) = value
end
class Dispatch
  def initialize(key) = @key = key
  def call(target, value) = target.send(@key, value)
end
class Errno::ENOENT
  def accept = Acceptor.new.accept
end
begin
  File.open("/nope/x")
rescue Errno::ENOENT => e
  e.accept
end
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
