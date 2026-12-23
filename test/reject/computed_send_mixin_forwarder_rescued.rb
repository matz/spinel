# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A rescued value may be an instance of the wrapper's class.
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
class Oops < StandardError
  def accept = Acceptor.new.accept
end
begin
  raise Oops
rescue => e
  e.accept
end
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
