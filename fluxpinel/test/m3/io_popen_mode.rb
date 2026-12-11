# The mode of IO.popen, as CRuby reads it: "r", "w" or "a", with "b" or "t"
# and an encoding after ":". "b" and the encoding are those of the handle,
# and nil is the default mode. A mode that CRuby does not know, and an
# option that spawn refuses, is an ArgumentError with no descriptor left
# open.
require "tmpdir"
dir = Dir.mktmpdir("fx_popen_mode")
f = File.join(dir, "o.txt")
IO.popen(["tr", "a-z", "A-Z"], "a", out: f) { |w| w.puts "append" }
p File.read(f)
p IO.popen(["printf", "ab"], "rb") { |o| [o.external_encoding, o.read.encoding] }
p IO.popen(["printf", "ab"], "r:BINARY") { |o| o.read.encoding }
p IO.popen(["printf", "ab"], "rt:UTF-8") { |o| o.read.encoding }
p IO.popen(["printf", "ab"], "rb:UTF-8") { |o| o.read.encoding }
p IO.popen("cat >/dev/null", "wb") { |w| w.external_encoding }
p IO.popen("cat >/dev/null", "w") { |w| w.external_encoding }
p IO.popen("cat >/dev/null", "w:UTF-8") { |w| w.external_encoding }
p IO.popen(["echo", "x"], nil, &:read)
io = IO.popen(["printf", "ab"], "rb")
p io.read.encoding
io.close
# "b" is the binary mode of the handle, with an encoding after it too; a
# letter can repeat
reads = ->(m) { IO.popen(["printf", "ab"], m) { |o| [o.binmode?, o.external_encoding, o.read.encoding] } }
writes = ->(m) { IO.popen("cat >/dev/null", m) { |w| [w.binmode?, w.external_encoding] } }
p reads.("r"), reads.("rb"), reads.("rt"), reads.("rb:UTF-8"), reads.("r:BINARY"), reads.("rbb"), reads.("rtt")
p writes.("w"), writes.("wb"), writes.("wb:UTF-8"), writes.("wbb"), writes.("ab")
# a name that no encoding has is a warning, and the handle keeps its
# default
p reads.("r:"), reads.("r:NOSUCH"), reads.("rb:"), writes.("w:"), writes.("w:NOSUCH")
# an internal encoding after such a name is that of a read
internal = ->(m) { IO.popen(["printf", "ab"], m) { |o| [o.binmode?, o.read.encoding] } }
p internal.("r:NOSUCH:ASCII-8BIT"), internal.("r::BINARY"), internal.("rb:NOSUCH:BINARY")
p internal.("r:NOSUCH:UTF-8"), internal.("r:NOSUCH:NOSUCH2"), writes.("w:NOSUCH:UTF-8")
before = Dir.children("/dev/fd").size
["wr", "rw", "x", "", "rbt", "rtb", "rbtb", "rbbt", "rx", "re", "wx", "wxz", "wr:UTF-8"].each do |m|
  IO.popen("true", m) { |o| o.close }
rescue ArgumentError => e
  p e.message
end
[-> { IO.popen("cat", "w", in: File::NULL) { |w| w.puts 1 } },
 -> { IO.popen("echo", "r", out: File::NULL) { |o| o.read } },
 -> { IO.popen("cat", "w", out: true) { |w| w.puts 1 } },
 -> { IO.popen("cat", "w", err: :bogus) { |w| w.puts 1 } },
 -> { Process.spawn("true", out: :bogus) },
 -> { Process.spawn("true", out: "a\0b".to_sym) },
 -> { Process.spawn("true", out: 1.5) }].each do |l|
  l.call
rescue ArgumentError => e
  p e.message
end
p Dir.children("/dev/fd").size - before
File.delete(f)
Dir.rmdir(dir)
