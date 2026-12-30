# IO#flush returns the receiver when the class is known only at run time.
require "stringio"

def flushed(io) = io.flush

ios = [$stdout, 1]
io = ios[0]
p io.flush.equal?($stdout)
io.flush.puts "chained"
other = flushed(ios[0])
p other.equal?($stdout), other.class, other.fileno
io.flush
io&.flush&.puts "safe"
begin
  io.flush(1)
rescue ArgumentError => e
  puts e.message
end
begin
  ios[1].flush
rescue NoMethodError => e
  puts e.message
end

buffer = [StringIO.new("text"), 1][0]
p buffer.flush.equal?(buffer), buffer.flush.read
