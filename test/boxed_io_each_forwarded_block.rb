# A forwarding each on a wrapper whose @io may be another class's value
# walks an IO's lines when the IO is there.
class Wrapped
  def initialize(io) = @io = io
  def each(*args, **opts, &block) = @io.each(*args, **opts, &block)
end

Wrapped.new({}) if ARGV.size > 99
r, w = IO.pipe
w.write("a\nb\n")
w.close
Wrapped.new(r).each { |a| p a }

File.write("/tmp/spinel_boxed_io_each.txt", "x\ny\n")
File.open("/tmp/spinel_boxed_io_each.txt") do |f|
  res = Wrapped.new(f).each { |a| p a.chomp }
  p res.equal?(f)
end
Wrapped.new([1, 2]).each { |a| p a }
File.delete("/tmp/spinel_boxed_io_each.txt")
