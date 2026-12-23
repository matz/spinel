# File.read and File.binread accept nil as their offset argument (as
# Pathname#read and Pathname#binread pass File.read(@path, length, offset)).
require "pathname"
require "tmpdir"

Dir.mktmpdir("fx_read_nil_off") do |dir|
  path = File.join(dir, "sample.txt")
  File.write(path, "hello world")

  p File.read(path, nil, nil)
  p File.read(path, 5, nil)
  p File.read(path, nil, 6)
  p File.read(path, 5, 6)
  p File.binread(path, nil, nil)
  p File.binread(path, 5, nil)
  p File.binread(path, nil, 6)
  p File.binread(path, 5, 6)
  p Pathname(path).read
  p Pathname(path).read(5)
  p Pathname(path).binread
  p Pathname(path).binread(5)
end
