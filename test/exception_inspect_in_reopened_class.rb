# A reopened builtin exception's #inspect and #to_s, for its own exceptions,
# those the runtime raises, and a subclass of it.
class ArgumentError
  def inspect = "arg!"
  def to_s = "text"
end
class LookupError < ArgumentError; end
class IndexError
  def inspect = "index!"
end

e = ArgumentError.new("a")
p e
p [e], {k: e}
puts e.inspect, "#{[e]}"
begin
  Integer("z")
rescue => x
  puts x.inspect
  p x, [x]
end
p LookupError.new("b")
puts LookupError.new("b"), "#{LookupError.new("b")}", LookupError.new("b").inspect
[KeyError.new("k"), StopIteration.new("s"), RuntimeError.new("c")].each { |v| p v }
