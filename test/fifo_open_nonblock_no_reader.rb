require "tmpdir"

# File::NONBLOCK on a FIFO with no reader answers ENXIO, as open(2) does
f = File.join(Dir.tmpdir, "sp_nb_fifo_#{Process.pid}")
File.mkfifo(f)
begin
  File.open(f, File::WRONLY | File::NONBLOCK)
rescue => e
  p e.class
end
File.delete(f)
