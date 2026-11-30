# A read that found the end of the data does not end the handle: when the
# file grows, or a terminal in a polling mode gets a key after a read that
# found none, the next read answers the new bytes, as CRuby's does. The
# stream's end-of-file flag stayed set after the empty read, and every read
# after it answered nil.
require "tmpdir"
Dir.mktmpdir do |d|
  path = File.join(d, "grow.txt")
  File.write(path, "a")
  File.open(path) do |f|
    p f.getbyte, f.getbyte
    File.write(path, "b", mode: "a")
    p f.getbyte, f.getbyte
    File.write(path, "cd\n", mode: "a")
    p f.getc, f.read
    File.write(path, "e", mode: "a")
    p f.read(1), f.eof?
  end
end
