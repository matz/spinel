# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# false reaches the mixin through its own class, where true has another method.
module Stream
  def close_read = :cr
end
class Acceptor
  def accept = extend(Stream)
end
class TrueClass
  def accept = :ok
end
class FalseClass
  def accept = Acceptor.new.accept
end
class Listener
  def read(value) = value
end
class Dispatch
  def initialize(key) = @key = key
  def call(target, value) = target.send(@key, value)
end
false.accept
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
