# CSV reads from and writes to an IO or a StringIO, writes into the String it
# is given, and CSV.open keeps its file's mode: "a" appends, no block leaves
# it open until #close. CSV.foreach without a block is an Enumerator.
require "csv"
require "stringio"

base = "/tmp/spinel_csv_io_#{Process.pid}"
path = base + ".csv"
File.write(path, "a,b\n1,2\n3,4\n")

CSV.open(path, "a") { |c| c << [5, 6] }
puts File.read(path)
p CSV.open(path, "a+") { |c| c << [7, 8]; :answer }
c = CSV.open(path)
p c.path == path, c.closed?, c.shift, c.lineno, c.eof?, c.read, c.eof?, c.shift
p c.close, c.closed?
c = CSV.open(base + ".out", "w")
c << [1, "x y"] << ["q\"", nil]
c.flush
puts File.read(base + ".out")
c.close
begin
  CSV.open(base + ".out", "w") { |out| out << [9]; raise "stop" }
rescue RuntimeError => e
  p e.message, File.read(base + ".out")
end
begin
  CSV.open(base + ".none")
rescue Errno::ENOENT => e
  p e.class
end

p CSV.foreach(path).to_a
p CSV.foreach(path, headers: true).map { |r| r["b"] }
CSV.foreach(path, "r", headers: true, converters: :integer) { |r| p r.to_h if r["a"] == 7 }
rows = CSV.foreach(path)
p rows.next, rows.next

io = StringIO.new("a,b\r\n1,2\r\n")
c = CSV.new(io, headers: true)
p c.row_sep, c.read, c.to_io.equal?(io)
p CSV.parse(StringIO.new("a;b\n1;2\n"), col_sep: ";")
File.open(path) { |f| p CSV.parse(f, headers: true).size }
File.open(path) { |f| f.gets; p CSV.new(f).shift }
p CSV.parse_line(StringIO.new("x,y\nz\n"))
sink = StringIO.new
c = CSV.new(sink, headers: %w[h i], write_headers: true)
c << [1, 2]
p sink.string, c.string
$stdout.sync = true
CSV.new($stdout) << [1, "two words", nil]

text = +""
CSV.new(text) << [1] << [2]
p text
text = +"0123456789"
CSV.new(text) << [1, 2]
p text
p CSV.generate(+"head\n") { |g| g << [1] }
begin
  CSV.new("frozen") << [1]
rescue IOError => e
  p e.message
end

c = CSV.new("a\nb\n\"c")
p c.each.next, c.eof?, c.shift, c.eof?
begin
  c.shift
rescue CSV::MalformedCSVError => e
  puts e.message
end
c = CSV.new("h\n1\n", headers: true)
p c.eof?, c.shift.to_h, c.eof?, c.rewind.class, c.shift.to_h
p CSV.new("k\nv\n", headers: true).to_a.class, CSV.new("k\nv\n", headers: true).read.class

File.write(path, "\uFEFFid,n\n1,2\n")
p CSV.read(path), CSV.foreach(path).first, CSV.open(path, &:shift), CSV.read(path, headers: true)["id"]
[path, base + ".out"].each { |f| File.delete(f) }

# a String has one position, for the reads and the writes
text = +"0123,x\nnext,y\n"
c = CSV.new(text)
c << [1, 2]
p c.shift, c.shift, c.shift
c << ["end"]
p text, c.shift
c.rewind
p c.read
