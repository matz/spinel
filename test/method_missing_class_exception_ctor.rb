# `k.exception(msg)` in a class with a method_missing builds the exception;
# the class's method_missing never sees the call.
class Slot
  def method_missing(sym, *args) = "mm:#{sym}"
  def respond_to_missing?(sym, include_all = false) = true

  def make(k) = k.exception("boom")
end

klass = [ArgumentError, RuntimeError][ARGV.size]
e = Slot.new.make(klass)
p e.class
p e.message
p Slot.new.anything
