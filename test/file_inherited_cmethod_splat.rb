# IO class methods reached through File, handed their arguments by a splat.
$f = "/tmp/spinel_file_inherited_splat.txt"
File.write($f, "ab\ncd\n")
def t
  yield
rescue ArgumentError, TypeError, SystemCallError => e
  [e.class, e.message]
end
def srt(x, *a) = x.sysopen(*a)
a = [$f]
p t { n = File.sysopen(*a); IO.for_fd(n).close; n.class }
p t { n = srt(File, $f); IO.for_fd(n).close; n.class }
p t { srt(File) }, t { srt(File, 1, 2, 3, 4) }
p t { File.binread(*a) }, t { File.readlines(*a) }, t { File.read(*a, 2) }, t { File.binread(*a, 2, 1) }
p t { File.copy_stream(*[$f, $f + "2"]) }, t { File.select(*[[], [], [], 0]) }
p t { File.foreach(*a).to_a }, t { File.binread(*[]) }, t { File.copy_stream(*a) }
File.delete($f, $f + "2")
