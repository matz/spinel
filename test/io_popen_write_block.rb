# IO.popen with a block and a write mode: the block writes the command's
# input, which ends when the block does, and $? is the command's status
require "tmpdir"
$stdout.sync = true
p IO.popen("cat", "w") { |io| io.write("hi\n") }
p $?.success?
IO.popen(["sh", "-c", "read a; read b; echo $b$a; exit 3"], "w") do |io|
  p io.sync
  io.puts "x", "y"
end
p $?.exitstatus
IO.popen("wc -c | tr -d ' '", "wb") { |io| io.write("\xff\x00z".b) }
IO.popen("cat", "w") { |io| io.puts "closed"; io.close }
p $?.success?

# the command's output redirected
path = File.join(Dir.tmpdir, "popen_write_#{$$}.txt")
begin
  IO.popen("cat", "w", out: path) { |io| io << "to " << "file" }
  p File.read(path)
ensure
  File.delete(path) if File.exist?(path)
end

# a command picked at run time, and a block that raises
cmd = case ARGV.size
      when 0 then "cat"
      when 1 then "cat -n"
      end
begin
  IO.popen(cmd, "w") { |io| io.puts "sent"; raise "out" }
rescue RuntimeError => e
  p e.message, $?.success?
end
begin
  IO.popen(["definitely-not-a-command-xyz"], "w") { |io| io.puts 1 }
rescue SystemCallError => e
  p e.class
end

# the pipe's descriptor given again, an access mode CRuby does not know, and
# a redirect spawn refuses: ArgumentError, with nothing left open
def popen_error
  yield
rescue ArgumentError => e
  p e.message
end
a, b = IO.pipe
a.close
b.close
before = Dir.children("/dev/fd").size
popen_error { IO.popen("cat", "w", in: "/dev/null") { |io| io.puts 1 } }
popen_error { IO.popen("cat", "w", 0 => "/dev/null") { |io| io.puts 1 } }
popen_error { IO.popen("echo", "r", out: "/dev/null") { |io| io.read } }
popen_error { IO.popen("cat", "wr") { |io| io.puts 1 } }
popen_error { IO.popen("cat", "w", out: true) { |io| io.puts 1 } }
popen_error { IO.popen("cat", "w", err: :bogus) { |io| io.puts 1 } }
popen_error { Process.spawn("true", out: :bogus) }
popen_error { Process.spawn("true", out: "a\0b".to_sym) }
p Dir.children("/dev/fd").size - before

# an encoding suffix that takes the bytes as they are
# (od's columns differ between platforms: the bytes alone)
IO.popen("od -An -tx1 | tr -d ' \\n'; echo", "w:UTF-8") { |io| io.write("é") }
IO.popen(["printf", "ab"], "r:BINARY") { |io| p io.read.encoding }
