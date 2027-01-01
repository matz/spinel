require "csv"
require "tmpdir"

Encoding.default_external = Encoding::UTF_8

path = File.join(Dir.tmpdir, "spinel_csv_encoding_#{$$}.csv")
begin
  File.binwrite(path, "abc,d\nx,y\n")
  p CSV.read(path, encoding: "BINARY").first.first.encoding.name
  p CSV.readlines(path, external_encoding: "ASCII-8BIT").last.last.encoding.name
  CSV.foreach(path, encoding: Encoding::BINARY) { |row| p row.first.encoding.name }
  CSV.open(path, encoding: "UTF-8", headers: true) { |csv| p csv.encoding.name, csv.shift["abc"] }
  File.binwrite(path, "\xef\xbb\xbfabc,d\n")
  p CSV.read(path, encoding: "ASCII-8BIT").first.first.bytes
  p CSV.read(path).first.first.bytes
  p CSV.read(path, encoding: nil).first.first.bytes
  p CSV.read(path, encoding: "BOM|UTF-8").first.first.bytes
  p CSV.read(path, encoding: "BOM|UTF-8:UTF-8").first.first.bytes
  p CSV.open(path, encoding: "UTF-8") { |csv| csv.shift.first.bytes }
  CSV.foreach(path, encoding: "BINARY") { |row| p row.first.bytes }
  p CSV.open(path, "rb") { |csv| csv.shift.first.bytes }
ensure
  File.delete(path)
end
