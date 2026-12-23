require "csv"

p CSV.new("", col_sep: :";").col_sep
p CSV.new("", col_sep: 5).col_sep
p CSV.new("", quote_char: :"'").quote_char
p CSV.new("", quote_char: nil).quote_char
begin
  CSV.new("", col_sep: nil).col_sep
rescue => e
  p [e.class, e.message]
end
begin
  CSV.new("", quote_char: false).quote_char
rescue => e
  p [e.class, e.message]
end

p CSV.new("a,b\n").inspect
begin
  CSV.new("", col_sep: "").inspect
rescue => e
  p [e.class, e.message]
end
c = CSV.new("h1\na\n", headers: true)
c.shift
p c.inspect
p CSV.new("h1\na\n", headers: true).inspect
p CSV.new("", headers: ["a"]).inspect
p CSV.new("a,b\n", quote_char: nil).inspect
p CSV.new("h1\na\n", headers: true, skip_blanks: true, liberal_parsing: true).inspect

p CSV.new("", row_sep: nil).row_sep
p CSV.new("a\r\nb\r\n", row_sep: nil).row_sep
p CSV.new("a\r\nb\r\n").row_sep
p CSV.new("a\rb\r").row_sep
p CSV.new("a\r\nb\r\n", row_sep: :auto).row_sep
p CSV.new("\"x\ny\"\r\nz\r\n", row_sep: :auto).row_sep
p CSV.new("\"x\r\ny\"\nz\n", row_sep: :auto).row_sep
p CSV.new("", row_sep: :auto).row_sep
p CSV.new("a\n", row_sep: :foo).row_sep
p CSV.new("a\n", row_sep: 1).row_sep
begin
  CSV.new("a\n", col_sep: "").row_sep
rescue => e
  p [e.class, e.message]
end
begin
  CSV.new("a\n", quote_char: "''").row_sep
rescue => e
  p [e.class, e.message]
end
c = CSV.new("a,b", row_sep: :auto)
c.read
p c.row_sep
c = CSV.new("a\r\nb\r\n", row_sep: :auto)
c.read
p c.row_sep
p CSV.generate_line(["a"], row_sep: nil)
p CSV.generate_line(["a"], row_sep: :foo)
p CSV.generate_line(["a"], row_sep: 1)
p CSV.generate_line(["a", "b"], row_sep: :auto)
p CSV.generate(headers: ["a", "b"], write_headers: true, row_sep: :auto) { |csv| csv << [1, 2] }
p CSV.new(+"", row_sep: nil).tap { |csv| csv << ["a", "b"] }.string

c = CSV.new("a,b\nc,d\n")
c.shift
p c.lineno
c = CSV.new("h1\na\nb\n", headers: true)
c.shift
p c.lineno
c = CSV.new("a\n\"x\ny\"\nz\n")
c.shift
c.shift
p c.lineno
c = CSV.new("1,2\n3,4\n", headers: ["a", "b"])
c.shift
p c.lineno
c.read
p c.lineno
c = CSV.new("1,2\n3,4\n", headers: "a,b")
c.shift
p c.lineno
c = CSV.new("h1\n", headers: true)
c.shift
p c.lineno
c = CSV.new("", headers: true)
c.shift
p c.lineno
c = CSV.new("\n\na\n\nb\n", skip_blanks: true)
c.shift
p c.lineno
p c.each { |_| }
c = CSV.new("h\na\nb\n", headers: true)
c.headers
p c.lineno
c.read
p c.lineno
c.rewind
p [c.lineno, c.shift.to_h, c.lineno]
p c.each { |_| }
c = CSV.new(+"", row_sep: :auto)
c << ["a", "b"]
c << ["c", "d"]
p [c.string, c.lineno]
c = CSV.new(+"", headers: ["a", "b"], write_headers: true)
p c.lineno
c << [1, 2]
p c.lineno
c.rewind
p c.lineno

c = CSV.new("a,b\nc,d\n")
c.shift
p c.each { |_| }
c.read
p c.each { |_| }
c = CSV.new("é\r\nb\r\n")
c.shift
p c.each { |_| }
c = CSV.new("\"x\ny\",z\nw\n")
c.shift
p c.each { |_| }
c.rewind
p c.each { |_| }
p c.each { |_| }
["\"a,b\",c\nd,e\n", "\"a\"\"b\",c\nd,e\n", "\"\",c\nd,e\n"].each do |text|
  c = CSV.new(text)
  c.shift
  p [text, c.each { |_| 42 }, c.each { |_| 42 }]
end
p CSV.new("a,b\n\"c,d\",e\n").each { |_| 42 }
p CSV.new("\"a,b\",c\n", quote_char: nil).each { |_| 42 }
p CSV.new("a,b\n", liberal_parsing: true).each { |_| 42 }
p CSV.new("", liberal_parsing: true).each { |_| 42 }
c = CSV.new(+"", liberal_parsing: true)
c << ["a", "b"]
p c.each { |_| 42 }
c.rewind
p c.each { |_| 42 }
p CSV.new("'a::b'::c\n", col_sep: "::", quote_char: "'").each { |_| 42 }
p CSV.new("'a:b'::c\n", col_sep: "::", quote_char: "'").each { |_| 42 }

c = CSV.new(+"a\nb\n")
p c.shift
c << ["c"]
p c.shift
p c.shift

c1 = CSV.new(+"a\nb\n")
p c1.shift
c1 << ["c"]
rows1 = []
p [rows1, c1.each { |r| rows1 << r }]

c2 = CSV.new(+"a\nb\n")
p c2.read
c2 << ["c"]
p c2.shift
rows2 = []
p [rows2, c2.each { |r| rows2 << r }, c2.string]

c3 = CSV.new(+"a\nb\n")
p c3.shift
c3 << ["c"]
c3.rewind
p c3.read

c4 = CSV.new(+"")
c4 << ["x", "y"]
p c4.shift
c4.rewind
p c4.read

c5 = CSV.new(+"a\nb\n")
rows5 = []
ret5 = c5.each do |r|
  rows5 << r
  c5.string.clear
end
p [rows5, ret5, c5.string]
