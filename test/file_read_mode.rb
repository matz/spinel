# File.read with an option that is no encoding (mode:, universal_newline:),
# which stood in the slot of the length once
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_read_opts_#{Process.pid}")
File.write(path, "abc\r\nd")
p File.read(path, mode: "rb")
p File.read(path, mode: "rb").encoding
p File.read(path, 2, mode: "rb")
p File.read(path, 3, 2, mode: "r")
p File.read(path, universal_newline: true)
File.delete(path)
File.binwrite(path, "a\rb\r\nc")
p File.read(path, universal_newline: false)
p File.read(path, universal_newline: true)
p File.read(path, nil, 1, mode: "rb").encoding
File.delete(path)
