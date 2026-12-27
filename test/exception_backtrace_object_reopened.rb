# Object's backtrace answers for nil, an absent cause, and for any value that
# is no exception. An exception has its class's, or Exception's.
class Object
  def backtrace = :obj
end
class My < StandardError
  def backtrace = ["my"]
end
[My, RuntimeError].each do |k|
  begin
    raise k, "a"
  rescue => e
    p e.backtrace.class
    p e.cause.backtrace
    p e.cause&.backtrace
  end
end
p 5.backtrace
