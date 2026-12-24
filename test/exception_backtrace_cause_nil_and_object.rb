# Exception's own #cause and #backtrace come ahead of Object's for a rescued
# exception whose class defines neither, and nil has none of its own.
class Object
  def cause = :obj
end
class My < StandardError
  def cause = :mine
end
[My, RuntimeError].each do |k|
  begin
    raise k, "a"
  rescue => e
    p e.cause
  end
end
p 5.cause

class ArgumentError
  def backtrace = ["arg"]
end
begin
  raise "a"
rescue => e
  begin
    p e.cause.backtrace
  rescue NoMethodError => n
    puts n.message
  end
  p e.cause&.backtrace
end
[My.new("x"), RuntimeError.new("y"), 3].each { |v| p v.cause }
begin
  raise "z"
rescue => e
  p e.cause, e.cause.cause
end
