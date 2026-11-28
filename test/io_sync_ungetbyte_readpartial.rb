# readpartial on a sync stream returns an ungetbyte byte first, as CRuby
# does. On FreeBSD the unbuffered fread skipped the pushback.
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_sync_ungetbyte_#{Process.pid}.txt")
File.write(path, "AB")
File.open(path) do |f|
  f.sync = true
  f.ungetbyte(88)
  p f.readpartial(1)
  p f.readpartial(1)
  p f.readpartial(5)
end
File.delete(path)
