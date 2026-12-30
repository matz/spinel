require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_file_open_descriptor_#{Process.pid}")
File.write(path, "line\n")
mixed = ->(key) { { "fd" => key == "fd" ? IO.sysopen(path) : -1, "path" => path, "word" => :w }[key] }

p File.open(IO.sysopen(path)) { |f| f.gets }
p File.open(mixed["fd"], "r") { |f| f.gets }
p File.open(mixed["path"], File::RDONLY) { |f| f.gets }
f = File.new(mixed["fd"], "r", path: "named")
p f.path, f.gets
f.close
f = File.new(IO.sysopen(path), File::RDONLY)
p f.gets
f.close
p File.open(mixed["path"]) { |f| f.path == path }

fd = IO.sysopen(path)
p File.open(fd, autoclose: false) { |f| f.fileno == fd }
IO.for_fd(fd).close
begin
  File.new(mixed["word"])
rescue TypeError => e
  p e.message
end
File.delete(path)

# Kernel.open takes a path even when File.open accepts the descriptor.
fd = IO.sysopen(File::NULL)
begin
  Kernel.open(fd) { |f| f.gets }
rescue TypeError => e
  p e.class
end
IO.for_fd(fd).close
