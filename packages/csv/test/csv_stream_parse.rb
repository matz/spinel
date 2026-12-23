require "csv"

rows = []
begin
  CSV.parse("a,b\nc,\"d\n") { |r| rows << r }
rescue CSV::MalformedCSVError => e
  p e.class
end
p rows

rows = []
begin
  CSV.parse("h1,h2\na,b\nc,\"d\n", headers: true) { |r| rows << r.to_h }
rescue CSV::MalformedCSVError => e
  p e.class
end
p rows

seen = []
CSV.parse("a\nb\nc\n") { |r| seen << r; break }
p seen

p CSV.parse("a:b::c:::d", col_sep: "::")
p CSV.parse("a::\"b:c\"::d", col_sep: "::")
p CSV.parse("a1b1c", col_sep: 1)
p CSV.parse("a\"b\"c,d", col_sep: "\"")
p CSV.parse("a\";b\";c", col_sep: "\";")
p CSV.parse("a;\"b;c", col_sep: ";\"")

t = CSV.parse(",h2\na,b\n", headers: true)
p t.headers
p t[0][nil]
p t[nil]
p CSV.generate_line(["x:y", "plain", ":"], col_sep: "::")
p CSV.generate_line(["plain"], col_sep: "ab")
p CSV.generate_line(["x" * 31 + ":", "x" * 32 + ":"], col_sep: ":::")

p CSV.parse("§a,b§,c", quote_char: "§")
p CSV.generate_line(["a§b", "plain"], quote_char: "§")
p CSV.generate_line(["a''b", "c'd"], quote_char: "''")

p CSV.parse("a,b\rc,d\re,f")
p CSV.parse("a\"b,c\n", liberal_parsing: true)
p CSV.parse("\"ab\"x,c\n", liberal_parsing: true)

p CSV.parse("a,b\nc,d\n".freeze)
p CSV.generate_line(["a".freeze, "b,c".freeze])

long = "abcdefghij" * 30
parsed = CSV.parse("#{long},\"#{long}\"\"x\",é#{long}\n")
p parsed[0].map { |f| f.length }
p parsed[0][1][-4..-1]
p parsed[0][2][0..2]

begin
  CSV.parse("ab", col_sep: "")
rescue => e
  p [e.class, e.message]
end
begin
  CSV.parse("a,b", col_sep: nil)
rescue => e
  p [e.class, e.message]
end
begin
  CSV.parse("a,b", quote_char: "")
rescue => e
  p [e.class, e.message]
end
begin
  CSV.parse("a,b", quote_char: "''")
rescue => e
  p [e.class, e.message]
end
p CSV.parse("a,\"b,c\"", quote_char: nil)
p CSV.generate_line(["a", "b"], col_sep: "")
p CSV.generate_line(["a", "b"], col_sep: nil)
p CSV.generate_line(["a\nb", "c"], quote_char: "")

p CSV.parse("a,'b,c'", quote_char: :"'")
p CSV.parse("a,1b,c1", quote_char: 1)
begin
  CSV.parse("a,b", quote_char: false)
rescue => e
  p [e.class, e.message]
end

begin
  CSV.generate_line(["a'b", "plain"], quote_char: :"'")
rescue => e
  p e.class
end
begin
  CSV.generate_line(["a", "b"], quote_char: nil)
rescue => e
  p e.class
end

p CSV.parse("a,b\nc,d\n") { |_| }
p CSV.parse("h1\na\n", headers: true) { |_| }
p CSV.new("a,b\nc,d\n").each { |_| }

plain = "a,b\nc,d\n"
quoted = "\"a,b\",c\n"
[plain, "\"a\",b\n", quoted, "\"a\"\"b\",c\n", "\"a\nb\",c\n", ""].each do |text|
  p CSV.parse(text) { |_| :blk }
end
p CSV.parse(plain, liberal_parsing: true) { |_| :blk }
p CSV.parse(plain, liberal_parsing: true, quote_char: nil) { |_| :blk }
p CSV.parse(quoted, headers: true) { |_| :blk }
p CSV.parse("h1,h2\n" + quoted, headers: true) { |_| :blk }
p CSV.parse(plain, headers: true, liberal_parsing: true) { |_| :blk }
p CSV.parse(quoted + "\"open") { |_| break 42 }
p CSV.parse("h1,h2\n" + quoted + "\"open", headers: true) { |row| break row["h1"] }

s = +"a,b\nc,d\n"
got = []
ret = CSV.parse(s) { |r| got << r; s.clear }
p [got, ret, s]

s2 = +"h1,h2\n1,2\n3,4\n"
got2 = []
ret2 = CSV.parse(s2, headers: true) { |r| got2 << r.to_h; s2.clear }
p [got2, ret2, s2]

sep = +"::"
rows_sep = []
CSV.parse("a::b\nc::d\n", col_sep: sep) do |r|
  rows_sep << r
  sep.replace("--")
end
p [rows_sep, sep]

q = +"\""
rows_q = []
CSV.parse("\"a,b\",c\n\"d,e\",f\n", quote_char: q) do |r|
  rows_q << r
  q.replace("'")
end
p [rows_q, q]
