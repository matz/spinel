# ...and those of a reopened builtin exception answer for it and the classes
# below it, the runtime's for one above it.
class StandardError
  def backtrace = ["std"]
  def cause = :std
end
class Above < Exception; end
class Below < KeyError; end
p Exception.new("x").backtrace, Exception.new("x").cause
p Above.new("x").backtrace, Above.new("x").cause
p Below.new("x").backtrace, Below.new("x").cause
p ArgumentError.new("x").backtrace, ArgumentError.new("x").cause
[Exception, Above, Below, RuntimeError].each do |k|
  begin
    raise k, "r"
  rescue Exception => e
    p e.backtrace.class, e.cause
    p e.backtrace if e.is_a?(StandardError)
  end
end
