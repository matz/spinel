require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_fd_mode_#{$$}")
File.binwrite(path, "abc")
begin
  ["r:BINARY", "r:ascii-8bit", "rb:UTF-8", "r:UTF-8"].each do |mode|
    fd = IO.sysopen(path)
    io = IO.for_fd(fd, mode, autoclose: false)
    GC.start
    p io.binmode?, io.external_encoding.name, io.read.encoding.name
    io.close
    IO.new(fd).close
  end
  io = IO.new(IO.sysopen(path), "r:binary")
  p io.binmode?, io.external_encoding.name, io.read.encoding.name
  io.close
ensure
  File.delete(path)
end
# an encoding with no access mode before it is no mode
rd, wr = IO.pipe
[-> { IO.for_fd(rd.fileno, ":UTF-8") }, -> { IO.new(rd.fileno, ":UTF-8") }].each do |open|
  begin
    open.call
  rescue ArgumentError => e
    puts e.message
  end
end
