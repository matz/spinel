require "pathname"
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_path_lines_#{$$}")
file = Pathname.new(path)
begin
  File.write(path, "ab\ncd\n")
  p file.each_line(encoding: "ASCII-8BIT", chomp: true) { |line| p line, line.encoding.name }
  file.each_line("\n", 2, external_encoding: "BINARY") { |line| p line, line.encoding.name }
  p(file.each_line(encoding: "BINARY") { |line| break line })
  p file.each_line(encoding: "BINARY", chomp: true).first
  lines = file.each_line(encoding: "BINARY", chomp: true)
  File.write(path, "other\n")
  lines.each { |line| p line, line.encoding.name }
  File.binwrite(path, "\xef\xbb\xbfabc\nxyz\n")
  file.each_line(encoding: "BOM|UTF-8") { |line| p line.bytes }
ensure
  File.delete(path)
end
