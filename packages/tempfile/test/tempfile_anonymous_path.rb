# Tempfile.create(anonymous: true): the unlinked file, rewrapped as CRuby
# does -- #path is "#{tmpdir}/", no file there -- and it survives a GC of
# the first handle.
require "tempfile"
t = Tempfile.create(anonymous: true)
p t.path == "#{Dir.tmpdir}/", File.file?(t.path), t.closed?
t.write("data"); t.rewind; p t.read
t.close
r = Tempfile.create(anonymous: true) { |f| f.write("x"); f.rewind; [f.read, f.path == "#{Dir.tmpdir}/"] }
p r
t = Tempfile.create(anonymous: true, binmode: true)
200.times { "x" * 1000 }
GC.start
t.write("data"); t.rewind; p t.read, t.binmode?
t.close
p t.closed?
