# CSV::MalformedCSVError names the row it is raised in, in its message and
# its line_number; a field of invalid bytes raises InvalidEncodingError, and
# a nil source ArgumentError.
require "csv"

def try(what)
  p yield
rescue CSV::MalformedCSVError => e
  puts "#{what}: #{e.class}: #{e.message} #{e.line_number} #{e.lineno}"
rescue ArgumentError => e
  puts "#{what}: #{e.message}"
end

["a,\"b", "a\nb,\"c\nd\ne", "\"a\nb\",c\nd,e\"f\n", "a\n\n\nb\"c\n", "\"a\nb\"x,c\n",
 "a\nb,\"c\"d", "x\n\xFF,a\n", "\"\xFF\"\n", "ok,\xFF", "\"a\"\"b"].each do |src|
  try(src.inspect) { CSV.parse(src) }
  try(src.inspect) { CSV.parse(src, skip_blanks: true) }
end
try("line") { CSV.parse_line("\"a") }
try("new") { CSV.new("a\n\"b").to_a }
begin
  CSV.parse("\xFF\n")
rescue CSV::InvalidEncodingError => e
  p e.encoding, e.is_a?(CSV::MalformedCSVError)
end

path = "/tmp/spinel_csv_malformed_#{Process.pid}.csv"
File.write(path, "a,b\n" * 5 + "c,\"d\n")
try("file") { CSV.read(path) }
begin
  CSV.foreach(path) { |row| row }
rescue CSV::MalformedCSVError => e
  p e.message
end
File.delete(path)

src = ARGV.empty? ? nil : "a"
try("nil") { CSV.parse(src) }
try("nil line") { CSV.parse_line(src) }
try("nil new") { CSV.new(src) }
p CSV.parse("\xFF,a\n".b)
