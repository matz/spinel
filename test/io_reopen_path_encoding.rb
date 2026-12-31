require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_reopen_path_#{$$}")
File.write(path, "abc")
begin
  f = File.open(path, "r")
  ["r:BINARY", "rb:UTF-8", "r:ascii-8bit", "r:UTF-8", "rb", "r"].each do |mode|
    f.reopen(path, mode)
    GC.start
    p [f.binmode?, f.external_encoding.name, f.read.encoding.name]
  end
  f.close
  f.reopen(path, "r:binary")
  p f.binmode?, f.external_encoding.name
  f.close
ensure
  File.delete(path)
end
