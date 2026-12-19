# CSV.parse hands each row to its block as the row is parsed, so rows
# ahead of a malformed one reach the block before the error, and a
# break stops the parse. Generating quotes a field holding any
# character of col_sep or quote_char. Every answer here is CRuby's.
require "csv"
require "tmpdir"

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

p CSV.parse("", headers: true).to_a
p CSV.parse("h1,h2\n", headers: true).to_a
p CSV.parse("\n\nh1,h2\na,b\n", headers: true, skip_blanks: true).to_a
p CSV.parse("\n\nh1,h2\na,b\n", headers: true).to_a
p CSV.parse("a,b\n1,2\n", headers: "").to_a
p CSV.parse("a,b\n1,2\n", headers: :first_row).to_a

t = CSV.parse("h1,h2,h1\na,b,c\nx,y,z\n", headers: true)
p t["h1"]
p t[0]["h1"]
p t["missing"]
p t[0].header?("h2")
p t[0].include?("nope")

t = CSV.parse("a,b\n1,2\n", headers: [:x, :y])
p t[0][:x]
p t[:y]

t = CSV.parse("h1,h2\na,b\nx,y\n", headers: true)
t[0]["h3"] = "new"
p t[0]["h3"]
p t[0].headers
p t[1]["h3"]
p t["h3"]
p [t[1].headers, t[1].header?("h3"), t[1].to_h]
t[1]["h3"] = "other"
p t["h3"]

key = +"extra"
t[0][key] = "value"
key.replace("changed")
p [t[0].headers, t[0]["changed"], t[0]["extra"]]
t[0]["other"] = "later"
key.replace("other")
p [t[0]["other"], t["other"]]

# The reader's headers affect future rows only.
c = CSV.new("h1,h2\na,b\nx,y\n", headers: true)
r0 = c.shift
c.headers[0] = "renamed"
r1 = c.shift
p [c.headers, r0.headers, r0["renamed"], r0["h1"], r1.headers, r1["renamed"], r1["h1"]]
c = CSV.new("h1,h2\na,b\nx,y\n", headers: true)
c.shift["h3"] = "new"
p [c.headers, c.shift.headers]
hdrs = [+"a", +"b"]
c = CSV.new("1,2\n3,4\n", headers: hdrs)
p [hdrs.equal?(c.headers), hdrs[0].frozen?]
r0 = c.shift
hdrs[0] = "z"
p [r0.to_h, c.shift.to_h]

CSV.parse("n,v\na,1\nb,2\n", headers: true, converters: :integer) { |row| p row.to_h }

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

# Row.new's third argument is CRuby's header_row flag
r = CSV::Row.new(["a", "b"], ["1", "2"], false)
p r["a"]
p CSV::Row.new(["a"], ["1"], true).header_row?
p CSV::Row.new(["a"], ["1"]).header_row?

# headers a caller later changes cannot reach parsed rows
hdrs = ["a", "b"]
r = CSV::Row.new(hdrs, ["1", "2"])
hdrs[0] = "z"
p [r["z"], r["a"], r.headers]
hdrs = ["a", "b"]
t = CSV.parse("1,2\n3,4\n", headers: hdrs)
hdrs[0] = "z"
p [t[0]["z"], t[0]["a"]]
t = CSV.parse("h1,h2\na,b\nx,y\n", headers: true)
t.headers[0] = "renamed"
p [t[0]["renamed"], t[0]["h1"], t[0].header?("renamed"), t[0].to_h]
t.headers.pop
t.headers.push("h3")
p [t[0]["h3"], t[0]["h2"]]
t[0]["h_new"] = "added"
p t["h_new"]
p t.headers

# a key whose == matches a header but whose eql? does not
class LikeH1
  def to_str
    "h1"
  end

  def ==(other)
    other == "h1"
  end
end
t = CSV.parse("h1,h2\na,b\n", headers: true)
p [t[0][LikeH1.new], t[0].header?(LikeH1.new)]

# quote_char is read through to_s on the parsing side
p CSV.parse("a,'b,c'", quote_char: :"'")
p CSV.parse("a,1b,c1", quote_char: 1)
begin
  CSV.parse("a,b", quote_char: false)
rescue => e
  p [e.class, e.message]
end

# The block forms return the input for simple rows.
p CSV.parse("a,b\nc,d\n") { |_| }
p CSV.parse("h1\na\n", headers: true) { |_| }
p CSV.new("a,b\nc,d\n").each { |_| }

# With a block, parse returns nil if CRuby uses its robust parser.
plain = "a,b\nc,d\n"
quoted = "\"a,b\",c\n"
[plain, "\"a\",b\n", quoted, "\"a\"\"b\",c\n", "\"a\nb\",c\n", ""].each do |text|
  p CSV.parse(text) { |_| :blk }
end
p CSV.parse(plain, liberal_parsing: true) { |_| :blk }
p CSV.parse(plain, liberal_parsing: true, quote_char: nil) { |_| :blk }
# The switch can happen in the header itself or in a later row.
p CSV.parse(quoted, headers: true) { |_| :blk }
p CSV.parse("h1,h2\n" + quoted, headers: true) { |_| :blk }
p CSV.parse(plain, headers: true, liberal_parsing: true) { |_| :blk }
# A break still returns its value without reading the malformed row.
p CSV.parse(quoted + "\"open") { |_| break 42 }
p CSV.parse("h1,h2\n" + quoted + "\"open", headers: true) { |row| break row["h1"] }

# foreach opens the file before checking options, even on an empty file.
Dir.mktmpdir("sp_csv_stream_parse_") do |dir|
  path = File.join(dir, "sample.csv")
  begin
    CSV.foreach(path, col_sep: "") { |_| }
  rescue => e
    p e.class
  end
  File.write(path, "a,\"b,c\"\nd,e\n")
  got = []
  ret = CSV.foreach(path, quote_char: nil) { |row| got << row }
  p got
  p ret
  got = []
  CSV.foreach(path, col_sep: :",") { |row| got << row }
  p got
  p CSV.foreach(path) { |_| break 42 }
  p CSV.foreach(path) { |_| 42 }
  p CSV.foreach(path, headers: true) { |_| 42 }
  ["\"a\"\"b\",c\n", "\"a\nb\",c\n", "\"\",c\n", "\"a\",c\n"].each do |text|
    File.write(path, text)
    p [text, CSV.foreach(path) { |_| 42 }]
  end
  File.write(path, "a,b\n")
  p CSV.foreach(path, liberal_parsing: true) { |_| 42 }
  p CSV.foreach(path, quote_char: nil, liberal_parsing: true) { |_| 42 }
  begin
    CSV.foreach(path, col_sep: nil) { |_| }
  rescue => e
    p [e.class, e.message]
  end
  File.write(path, "")
  begin
    CSV.foreach(path, col_sep: "") { |_| }
  rescue => e
    p [e.class, e.message]
  end
  begin
    CSV.foreach(path, quote_char: "''") { |_| }
  rescue => e
    p [e.class, e.message]
  end

  # A single sample can extend past 32 KiB even with an empty block.
  p CSV.foreach(path) { |_| }
  File.write(path, "a")
  p CSV.foreach(path) { |_| }
  chunk = "a,b\n" * 8192
  prefix = "a" * 32_767
  [chunk, prefix + "\r\n", prefix + "\rx", prefix + "é", "a" * 32_768 + "\n",
   chunk + "x", chunk + "a,b\n", chunk * 2, "é" * 16_384 + "x"].each do |text|
    File.write(path, text)
    count = 0
    result = CSV.foreach(path) do |_|
      count += 1
      nil
    end
    p [text.bytesize, count, result.nil? ? nil : result.bytesize, result == text]
  end

  # Finish a split UTF-8 character, or read a whole one after CR.
  # Any byte beyond it puts the input in the multi-sample case.
  [prefix + "é", "a" * 32_766 + "éx",
   prefix + "€", "a" * 32_766 + "€", "a" * 32_765 + "€x",
   prefix + "\ré", prefix + "\réx", prefix + "\r€", prefix + "\r𐀀",
   prefix + "é" + "x" * 100, prefix + "é\n",
   "a" * 32_764 + "𐀀", "a" * 32_765 + "𐀀", "a" * 32_766 + "𐀀",
   prefix + "𐀀", prefix + "𐀀x"].each do |text|
    File.write(path, text)
    result = CSV.foreach(path) { |_| 42 }
    p [text.bytesize, result.is_a?(String) ? result == text : result]
  end

  # Only a final unterminated record can return the block value.
  File.write(path, chunk + "x,y")
  p CSV.foreach(path) { |_| 42 }
  p CSV.foreach(path) { |row| row[0] }
  p CSV.foreach(path) { |_| false }
  p CSV.foreach(path, headers: true) { |_| 42 }
  p CSV.foreach(path, liberal_parsing: true) { |_| 42 }
  File.write(path, "h" * 32_769)
  p CSV.foreach(path, headers: true) { |_| 42 }
  [chunk + "x,y\n", chunk + "\"x,y\",z", "\"x,y\",z\n" + chunk + "x,y"].each do |text|
    File.write(path, text)
    p [text.bytesize, CSV.foreach(path) { |_| 42 }]
  end
  File.write(path, chunk + "\n\nx\"y\n")
  begin
    CSV.foreach(path, skip_blanks: true) { |_| }
  rescue CSV::MalformedCSVError => e
    p e.message
  end
  File.write(path, "h1\n1,2\n3,4,5,6\n")
  CSV.foreach(path, headers: true) { |row| p [row.headers, row.to_a] }

  # CRLF, an escaped quote, and a UTF-8 character split across chunks.
  File.write(path, "a" * 32_767 + "\r\nb,c\r\n")
  CSV.foreach(path) { |row| p row.map(&:bytesize) }
  File.write(path, "\"" + "x" * 32_766 + "\"\"y\nz\",c\nend,d\n")
  CSV.foreach(path) { |row| p [row[0][-3, 3], row[1]] }
  File.write(path, "a" * 32_767 + "é::b\nx\"y::c\n")
  CSV.foreach(path, col_sep: "::", liberal_parsing: true) do |row|
    p [row[0][-1], row[0].valid_encoding?, row[1]]
  end
end

# the writer refuses a non-String quote_char, as CRuby's does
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

# the separator readers answer normalized values and raise on bad ones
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

# headers are padded with nil to the row width
t = CSV.parse("a,b\n1,2\n", headers: [])
p [t.headers, t[0].headers, t.to_a]
t = CSV.parse("1,2,3\n", headers: ["a"])
p [t.headers, t[0][nil]]
t = CSV.parse("1,2\n", headers: "\n")
p [t.headers, t.size, t.to_a]
p CSV::Row.new(["a"], ["1", "2"]).headers
t = CSV.parse("h1\n1,2,3\n4,5\n", headers: true)
p [t.headers, t[0][nil], t[1][nil]]
p [t[1].headers, t[1].to_a]
t = CSV.parse("h1\n1,2\n3,4,5,6\n", headers: true)
p [t[1].headers, t[1].to_a]
t[0]["h9"] = "x"
t[1]["h9"] = "y"
p [t[0].to_a, t[1].to_a]
p CSV::Row.new(["a", "b", "c"], ["1"]).fields

# header strings are frozen, the caller's included
p CSV.parse("h1,h2\n", headers: true).headers[0].frozen?
p CSV.parse("", headers: [+"h1"]).headers[0].frozen?
t = CSV.parse("h1,h2\na,b\n", headers: true)
p t.headers[0].frozen?
begin
  t.headers[0].replace("mut")
rescue => e
  p e.class
end
s = "h1"
CSV::Row.new([s], ["1"])
p s.frozen?
t[0]["h" + "3"] = "x"
p t.headers[2].frozen?

# inspect answers CRuby's shape and raises on bad separators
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

# Auto detection uses even a quoted line end before the first read.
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

# lineno counts rows consumed, header row included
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

# The robust parser stays active across shift and subsequent each calls.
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

s = +"a,b\nc,d\n"
got = []
ret = CSV.parse(s) { |r| got << r; s.clear }
p [got, ret, s]

s2 = +"h1,h2\n1,2\n3,4\n"
got2 = []
ret2 = CSV.parse(s2, headers: true) { |r| got2 << r.to_h; s2.clear }
p [got2, ret2, s2]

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

c5 = CSV.new(+"a\nb\n")
rows5 = []
ret5 = c5.each do |r|
  rows5 << r
  c5.string.clear
end
p [rows5, ret5, c5.string]
