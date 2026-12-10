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
