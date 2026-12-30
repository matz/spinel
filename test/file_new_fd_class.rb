# An unnamed File differs from a File with an empty path, before
# and after close. IO.for_fd on the same descriptor stays an IO.
def shown(f)
  p f.class, f.is_a?(File), f.path, f.inspect.sub(/fd \d+/, "fd N")
  f.close
  p f.inspect
end

shown(File.new(IO.sysopen(File::NULL)))
shown(File.new(IO.sysopen(File::NULL), "r", path: ""))
shown(File.new(IO.sysopen(File::NULL), "r", path: "named"))

io = IO.for_fd(IO.sysopen(File::NULL))
shown(File.new(io.fileno, autoclose: false))
p io.class, io.is_a?(File)
io.close
