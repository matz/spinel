# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A call on a String reaches the mixin through a method of the reopened class.
module Stream
  def close_read = :cr
end
class Acceptor
  def accept = extend(Stream)
end
class String
  def accept = Acceptor.new.accept
end
class Dispatch
  def initialize(key) = @key = key
  def call(target, value) = target.send(@key, value)
end
class Listener
  def read(value) = value
end
"x".accept
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
