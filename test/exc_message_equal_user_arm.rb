class W
  def equal?(o) = "W got #{o}"
end
e = StandardError.new(+"boom")
m = e.message
z = ARGV.size == 0 ? W.new : m
p z.equal?(e.message)
p z.equal?(m)
