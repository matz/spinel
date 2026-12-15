# io.puts with a splatted Array writes each element as a line of its own,
require "tmpdir"
# as CRuby's does: a nested Array is flattened, nil is an empty line, an
# empty splat adds nothing, and puts with only empty splats is a bare puts.

a = ["x", "y"]
e = []
mixed = [1, nil, [2, [3]], :s]

$stdout.puts "h", *a
STDOUT.puts *a, "t"
$stdout.puts *e
puts "--"
$stdout.puts *e, *e
puts "--"
$stdout.puts "only", *e
$stdout.puts *mixed
$stdout.puts *a, *mixed, "end"
$stdout.print "p", *a, "\n"

# a receiver whose type is known only at run time
ios = [$stdout, "str"]
io = ios[0]
io.puts "poly", *a

# a File, the shape of an error log
def log_error(path, error)
  detail = ["#{error.class}: #{error.message}", *["  frame 1", "  frame 2"]]
  File.open(path, "w") { |f| f.puts "[log] internal error", *detail }
end
path = File.join(Dir.tmpdir, "spinel_io_puts_splat_#{Process.pid}.txt")
begin
  raise ArgumentError, "boom"
rescue => err
  log_error(path, err)
end
print File.read(path)
File.delete(path)
