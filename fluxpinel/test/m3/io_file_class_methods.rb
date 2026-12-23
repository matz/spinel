require "tmpdir"

Dir.mktmpdir do |dir|
  path = File.join(dir, "sample.txt")
  p IO.write(path, "alpha\nbeta\ngamma\n")
  p IO.read(path)
  p IO.read(path, 5, 6)
  p IO.readlines(path)
  p IO.readlines(path, chomp: true)

  bpath = File.join(dir, "sample.bin")
  p IO.binwrite(bpath, "\x00\x01\x02\x03".b)
  b = IO.binread(bpath)
  p [b.encoding, b.bytes]
  p IO.binread(bpath, 2, 1).bytes
end
