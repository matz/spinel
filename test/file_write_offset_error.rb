require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "data")
  File.write(path, "abc")
  begin
    p File.write(path, "x", -1)
  rescue Errno::EINVAL => e
    p [e.class, e.message.include?("rb_io_seek"), e.message.end_with?(path)]
  end
  begin
    p File.binwrite(path, "y", -1)
  rescue Errno::EINVAL => e
    p e.class
  end
  p File.read(path)
  p File.binwrite(path, "x", 1)
  p File.read(path)
end
