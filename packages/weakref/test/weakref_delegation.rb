require "weakref"

class Connection
  def closed? = false
  def message(prefix) = yield(prefix)
  private def hidden = 9
end

connection = Connection.new
w = WeakRef.new(connection)
p WeakRef < Delegator
p w.closed?
p w.message("ok") { |s| s.upcase }
p [w.respond_to?(:message), w.respond_to?(:hidden)]

text = "a string"
p WeakRef.new(text).upcase
