# A builtin's own constants looked up by a name known only at run time,
# through the builtin itself or a value that holds it: const_get and
# const_defined?, with the inherited lookup and the own-only one (File
# reaches IO's and File::Constants' only through the inherited lookup)
i = ARGV.size
vs = [Float, Integer, Errno, File, IO, Process, Encoding, Math, Regexp]
v = vs[i]
n = [:DIG, :X][i]
p v.const_get(n)
p v.const_defined?(n)
p Float.const_get(n)
p Float.const_defined?(n)
[[Errno, :ENOENT], [Errno, :EWOULDBLOCK], [File, :RDONLY], [File, :SEEK_SET], [File, :SEPARATOR], [File, :Stat],
 [File, :WaitReadable], [File, :NULL], [IO, :SEEK_END], [IO, :RDONLY], [Process, :WNOHANG], [Process, :Status],
 [Encoding, :UTF_8], [Encoding, :BINARY], [Math, :PI], [Regexp, :MULTILINE], [Float, :NAN],
 [Encoding, :CompatibilityError], [File, :Constants]].each do |k, c|
  w = vs[vs.index(k) + i]
  s = [c, :Nope][i]
  p [k, c, w.const_get(s), w.const_defined?(s), w.const_defined?(s, false)]
end
p Process.const_get([:RLIMIT_NOFILE][i]).is_a?(Integer)
p Errno.const_defined?([:NOPE][i])
p File.const_defined?([:RDONLY][i], false)
p Errno.const_get([:EWOULDBLOCK][i])
begin
  v.const_get([:NOPE][i])
rescue NameError => e
  p e.message
end
begin
  [Object, Float][i].const_get([:NOPE][i])
rescue NameError => e
  p e.message
end
