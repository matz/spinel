# Read the child's output after closing its input.
IO.popen("cat", "r+") do |io|
  io.puts "hi"
  io.close_write
  p io.read
end
p $?.exitstatus
io = IO.popen(["tr", "a-z", "A-Z"], "r+b")
io.write "abc"
io.close_write
p io.read, io.pid.class
io.close
p $?.success?, io.closed?
IO.popen("cat", "w+") do |f|
  f << "x\ny\n"
  f.close_write
  p f.gets, f.each_line.to_a
end
[{ in: File::NULL }, { out: File::NULL }].each do |options|
  IO.popen("cat", "r+", **options)
rescue ArgumentError => e
  p e.class
end
begin
  IO.popen(["/nonexistent_cmd"], "r+")
rescue Errno::ENOENT => e
  p e.class
end
IO.popen("exit 3", "r+") { }
p $?.exitstatus
