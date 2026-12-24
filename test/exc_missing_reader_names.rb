# A reader only some exception classes have is asked of the object's class:
# one without it runs method_missing.
class StandardError
  def method_missing(n, *a) = [:mm, n, a]
end

begin
  nil.zork
rescue NoMethodError => e
  p e.name, e.args, e.receiver
end
begin
  { a: 1 }.fetch(:b)
rescue KeyError => e
  p e.key, e.receiver, e.name
end
p StandardError.new.name, KeyError.new("x").zork, RuntimeError.new.key
p RuntimeError.new.key { 1 }, StandardError.new.name { |x| x }
seen = 0
p RuntimeError.new.receiver do
  seen += 1
end
p RuntimeError.new.key { seen += 1 }, seen
begin
  { a: 1 }.fetch(:b)
rescue KeyError => e
  p e.key { 1 }, e.receiver {}
end

# a name the exception's class does not take from the reopening keeps the raise
begin
  raise ScriptError, "m"
rescue ScriptError => e
  begin
    e.zork(7)
  rescue NoMethodError => x
    p x.name, x.args
  end
end
begin
  StandardError.new.cause.zork
rescue NoMethodError => x
  p x.name, x.message
end
