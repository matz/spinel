# A call reads its arguments before it is made: one that raises, a class
# variable nothing assigns, raises after the arguments ahead of it ran, and
# the call is never made. File.open leaves the file as it was.
require "tmpdir"

class H
  @@bin = "BINARY"
  def self.mk(path) = (puts "mk"; path)
  def self.md = (puts "md"; "w")
  def self.write(path) = File.open(path, "w", encoding: @@unset) { |f| f.write("x") }
  def self.write_mode(path, mode) = File.open(path, mode, encoding: @@unset) { |f| f.write("x") }
  def self.write_perm(path) = File.open(path, "w", 0o644, encoding: @@unset) { |f| f.write("x") }
  def self.create(path) = File.new(path, "w", encoding: @@unset)
  def self.made(path) = File.open(mk(path), "w", encoding: @@unset) { |f| f.write("x") }
  def self.two(path) = [File.open(mk(path), "r", encoding: @@bin) { |f| f.read.size },
                        File.open(mk(path), "w", encoding: @@unset) { |f| f.write("x") }]
  def self.nested(path) = File.basename(File.open(mk(path), "w", encoding: @@unset).path)
  def self.inner(path) = File.open(File.join(mk(Dir.tmpdir), File.basename(path)), "w", encoding: @@unset)
  def self.kwsplat(path, h) = File.open(mk(path), **h, encoding: @@unset) { |f| f.write("x") }
  def self.blk(path, &b) = File.open(mk(path), "w", encoding: @@unset, &b)
  def self.mode_after(path) = File.open(path, encoding: @@unset, mode: md) { |f| f.write("x") }
  def self.mode_before(path) = File.open(path, mode: md, encoding: @@unset) { |f| f.write("x") }
  def self.pair(a, b) = [a, b]
  def self.user = pair(mk("u"), @@unset)
  def self.center = "x".center(mk(5), @@unset)
  def self.read(path) = File.open(path, "r", encoding: @@bin) { |f| f.read.encoding }
  def self.read_made(path) = File.open(mk(path), "r", encoding: @@bin) { |f| f.read.encoding }
  def self.read_kwsplat(path, h) = File.open(mk(path), **h, encoding: @@bin) { |f| f.read.encoding }
  def self.handle(path) = File.new(path, "r", encoding: @@bin)
end

path = File.join(Dir.tmpdir, "spinel_file_open_encoding_cvar_unset.txt")
File.write(path, "keep")
[-> { H.write(path) }, -> { H.write_mode(path, "w") }, -> { H.write_perm(path) },
 -> { H.create(path) }, -> { H.made(path) }, -> { H.two(path) }, -> { H.nested(path) },
 -> { H.inner(path) }, -> { H.kwsplat(path, { mode: "w" }) }, -> { H.blk(path) { |f| f.write("x") } },
 -> { H.mode_after(path) }, -> { H.mode_before(path) }, -> { H.user }, -> { H.center }].each do |run|
  begin
    p run.call
  rescue NameError => e
    p e.class
  end
  p File.read(path)
end
p H.read(path)
p H.read_made(path)
p H.read_kwsplat(path, { mode: "r" })
f = H.handle(path)
p f.read.encoding
f.close
File.delete(path)
