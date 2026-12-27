# return_headers puts a header row ahead of the others, and a CSV answers for
# the options it was given and the row it read last.
require "csv"

rows = CSV.parse("a,b\n1,2\n", headers: true, return_headers: true, converters: :integer, header_converters: :symbol)
p rows.class, rows.headers, rows.map(&:header_row?), rows.map(&:to_a)
puts rows.to_csv
CSV.parse("1,2\n", headers: "a,b", return_headers: true) { |r| p [r.header_row?, r.fields] }
p CSV.parse("", headers: %w[a b], return_headers: true).map(&:to_h)
p CSV.parse_line("a\n1\n", headers: true, return_headers: true).header_row?
p CSV.parse_line("1\n", headers: ["x"], return_headers: true).to_a

c = CSV.new("a,b\n1,2\n3,4\n", headers: true, return_headers: true)
p c.return_headers?, c.header_row?, c.shift.header_row?, c.header_row?, c.shift.to_h, c.read.map(&:to_h), c.shift
c.rewind
p c.shift.header_row?
c = CSV.new("1\n", headers: ["k"], return_headers: true, header_converters: :symbol)
p c.map { |r| [r.header_row?, r.to_a] }
c = CSV.new("a\n", headers: true, return_headers: true)
p c.eof?, c.shift.header_row?, c.shift
path = "/tmp/spinel_csv_return_headers_#{Process.pid}.csv"
File.write(path, "h\n1\n")
CSV.foreach(path, headers: true, return_headers: true) { |r| p [r.header_row?, r.to_a] }
CSV.foreach(path, headers: ["z"], return_headers: true) { |r| p [r.header_row?, r.to_a] }
File.delete(path)

c = CSV.new("a,b\r\n\"c\r\nd\",e\r\nlast", skip_blanks: true)
p c.line, c.shift, c.line, c.shift, c.line, c.shift, c.line
c = CSV.new("#x\n\na,b\n#y\nc", skip_lines: /^#/, skip_blanks: true)
p c.shift, c.line, c.shift, c.line

c = CSV.new("a", converters: [:numeric, :integer], header_converters: [:symbol, ->(h) { h }], max_field_size: 3)
p c.converters, c.header_converters.size, c.header_converters[0], c.max_field_size, c.field_size_limit
p c.skip_blanks?, c.force_quotes?, c.return_headers?, c.header_row?, c.unconverted_fields?, c.skip_lines, c.pos
c.convert(:float)
p c.converters
c = CSV.new("a", skip_blanks: true, force_quotes: true, skip_lines: "#", field_size_limit: 5, headers: true)
p c.converters, c.skip_blanks?, c.force_quotes?, c.skip_lines, c.header_row?, c.max_field_size, c.field_size_limit
p CSV::DEFAULT_OPTIONS
