# The reader's options for what a line and a field are: row_sep, skip_lines,
# strip, max_field_size, field_size_limit, nil_value and empty_value.
require "csv"

def try
  p yield
rescue CSV::MalformedCSVError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

p CSV.parse("a,b|c,d|", row_sep: "|"), CSV.parse("a,\"b|\"\"c\"|d", row_sep: "|", skip_blanks: true)
p CSV.parse("a,b\r\nc,\"d\r\n\"\r\n\r\n", row_sep: "\r\n"), CSV.parse("a--b<>c--<>", row_sep: "<>", col_sep: "--")
try { CSV.parse("a,b\r\nc,d\r\n", row_sep: "\n") }
try { CSV.parse("a,b\nc,\nd", row_sep: "\r\n") }
try { CSV.parse("a\n\"b\"\r\nc", row_sep: "\n") }
try { CSV.parse("a|b\"c|", row_sep: "|") }
try { CSV.parse("a|\"b", row_sep: "|") }

p CSV.parse("# x\na,b\n#\n\nc # d,e\n", skip_lines: "#"), CSV.parse("# x\na,b\n c#\n", skip_lines: /\A#/)
p CSV.parse("#x\nh\n#y\n1\n", skip_lines: /^#/, headers: true, converters: ->(f, i) { [f, i.line] }).map(&:to_h)
p CSV.parse("a,\"x\n#y\"\n#z\n", skip_lines: /^#/)
try { CSV.parse("a", skip_lines: 1) }

p CSV.parse(" a, b\t,\" c \" ,\n", strip: true), CSV.parse("xax,xx,\"xbx\"x\n", strip: "x"), CSV.parse(" \n , \n", strip: true)
try { CSV.parse("a", strip: "") }
try { CSV.parse("a", strip: "xy") }
try { CSV.parse("a\tb", strip: true, col_sep: "\t") }
try { CSV.parse("a\tb", strip: "|", col_sep: "|") }

p CSV.parse("aa,\"bb\"\n", max_field_size: 2)
try { CSV.parse("a\naaaa,b\n", max_field_size: 2) }
try { CSV.parse("aa,\"bbb\"\n", field_size_limit: 3) }

p CSV.parse("a,,\"\"\n", nil_value: "N"), CSV.parse("a,,\"\"\n", empty_value: "E"), CSV.parse_line(",1", nil_value: "0", converters: :integer)
p CSV.parse("é, ü \n", strip: true), CSV.parse("aéb\n", col_sep: "é", strip: true)
try { CSV.parse("a", no_such: 1) }
p CSV.parse("\"a\"b,\"c\"\n", row_sep: "\n", liberal_parsing: true), CSV.parse("", row_sep: "|"), CSV.parse("a,b", row_sep: "|", strip: true)

c = CSV.new("a|b|", row_sep: "|", nil_value: 0)
p c.row_sep, c.shift, c.read
path = "/tmp/spinel_csv_read_options_#{Process.pid}.csv"
File.write(path, "\uFEFFa;b\n// no\nc; d\n")
opts = { col_sep: ";", skip_lines: %r{\A//}, strip: true }
p CSV.read(path, **opts), CSV.foreach(path, **opts).to_a, CSV.open(path, **opts, &:read), CSV.table(path, **opts).to_a
File.delete(path)
