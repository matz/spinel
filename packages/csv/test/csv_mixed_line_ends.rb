# A CSV keeps to the line end it uses first. Another one is an error, and with
# no quote_char a character of the field.
require "csv"

def try
  p yield
rescue CSV::MalformedCSVError => e
  puts e.message
end

try { CSV.parse("a,b\r\nc,d\n") }
try { CSV.parse("a\n\r\nb\n") }
try { CSV.parse("a,b\nc,d\r\n") }
try { CSV.parse("a\rb\r\nc\r") }
try { CSV.parse("a\n\"b\"\r\nc") }
try { CSV.parse("a\n\"b\"\r\nc", liberal_parsing: true) }
try { CSV.parse("a\n\"b\"x\"\r\nc", liberal_parsing: true) }
try { CSV.parse("\"a\r\nb\"\nc\n") }
p CSV.parse("a\rb\rc"), CSV.parse("a\r\nb\r\n"), CSV.parse("\"a\r\nb\",\"\n\"\r\nc\r\n")
p CSV.parse("a\r\nb\nc,\r\n", quote_char: nil), CSV.parse("a\nb\r\n", quote_char: nil)
p CSV.parse("\"a\"\"\"b,c\n", liberal_parsing: true)

c = CSV.new("a\nb\r\nc\n")
p c.shift
try { c.shift }
path = "/tmp/spinel_csv_mixed_line_ends_#{Process.pid}.csv"
File.binwrite(path, "abc,def\r\n" * 5000 + "x\n")
n = 0
begin
  CSV.foreach(path) { n += 1 }
rescue CSV::MalformedCSVError => e
  p n, e.message
end
File.delete(path)
