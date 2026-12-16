# IO.popen without a block (the close reaps the child and sets $?), with a
# mode of both ("r+"), a mode the run decides, an env Hash, and IO#pid

io = IO.popen("exit 3")
p io.read
p io.closed?
io.close
p io.closed?
p $?.exitstatus
io = IO.popen(["printf", "a\nb\nc\n"])
p io.readlines
io.close
p $?.success?
io = IO.popen("cat", "r+")
io.puts "one"
io.puts "two"
io.close_write
io.each_line { |l| p l }
io.close
p $?.exitstatus
r = IO.popen("tr a-z A-Z", "r+") { |f| f.write("hello"); f.close_write; f.read }
p r
p $?.success?
v = IO.popen(["echo", "blk"]) { |f| f.gets }
p v
io = IO.popen({"X_POPEN" => "envv"}, "echo $X_POPEN")
p io.gets
io.close
io = IO.popen("cat", "w")
io.write "w-mode\n"
io.close
p $?.exitstatus
io = IO.popen("echo x", "rb")
p io.read.encoding
io.close
begin
  IO.popen("true", "q")
rescue ArgumentError => e
  p e.message
end
io = IO.popen("echo y", mode: "r")
p io.read
io.close
io = IO.popen("sleep 0; echo z")
p io.gets
io.close
io = IO.popen("echo z")
p io.pid.is_a?(Integer)
io.close
p STDIN.pid
m = ARGV.empty? ? "r" : "w"
io = IO.popen("echo dyn", m)
p io.read
io.close
io = IO.popen("cat", "r+")
p io.class
p io.is_a?(IO)
io.write "abc"
io.close_write
p io.read
io.close
io.close_write
p io.closed?
io = IO.popen("echo e1; echo e2 1>&2", err: [:child, :out])
p io.read
io.close
p IO.popen(["sh", "-c", "exit 5"]) { |f| f.read }
p $?.exitstatus
