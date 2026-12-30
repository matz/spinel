# Keep an unsupported read-write mode out of the length slot.
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_read_opts_#{Process.pid}")
File.write(path, "abc")
p File.read(path, mode: "r+")
