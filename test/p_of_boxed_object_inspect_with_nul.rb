# p of an object held in a local the program also writes another value (so the
# value is boxed) writes the whole inspect, a NUL byte included, as p of the
# typed object does. The boxed line stopped at the NUL.
class R
  def inspect = "a\0b"
end
item = R.new
item = 1 if ARGV.size > 99
p item
puts item.inspect
puts item.inspect.bytesize
