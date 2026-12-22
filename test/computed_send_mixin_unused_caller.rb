# A method and a proc nothing calls name the method of a reopened builtin class
# that only a computed send could reach.
module Stream
  def close_read = :cr
end
class String
  def accept = extend(Stream)
end
class Listener
  def read(value) = value
end
class Dispatch
  def initialize(key) = @key = key
  def call(target, value) = target.send(@key, value)
end
def unused(value) = value.accept
UNUSED = proc { |value| value.accept }
p Dispatch.new([:re, :ad].join.to_sym).call(Listener.new, "x")
