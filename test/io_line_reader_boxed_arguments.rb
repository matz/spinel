# A line reader's separator or limit held in a boxed local: read by its own
# class, beside chomp: too, and refused when it is neither.
PATH = "/tmp/spinel_io_line_reader_boxed_arguments.txt"
File.write(PATH, "line1\nline2\nfini\n")

def try(name)
  print name, " "
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

def collect
  a = []
  yield a
  a
end

[2, "i", nil, "", -1, 1.7, :a].each do |x|
  p x
  try("foreach") { collect { |a| File.foreach(PATH, x) { |l| a << l } } }
  try("foreach chomp") { collect { |a| File.foreach(PATH, x, chomp: true) { |l| a << l } } }
  try("foreach two") { collect { |a| File.foreach(PATH, "n", x) { |l| a << l } } } unless x == "i" || x == ""
  try("each_line") { File.open(PATH) { |f| collect { |a| f.each_line(x) { |l| a << l } } } }
  try("each_line chomp") { File.open(PATH) { |f| collect { |a| f.each_line(x, chomp: true) { |l| a << l } } } }
  try("gets") { File.open(PATH) { |f| f.gets(x) } }
  try("gets chomp") { File.open(PATH) { |f| f.gets(x, chomp: true) } }
  try("readline chomp") { File.open(PATH) { |f| f.readline(x, chomp: true) } }
  try("readlines") { File.open(PATH) { |f| f.readlines(x) } }
  try("readlines chomp") { File.open(PATH) { |f| f.readlines(x, chomp: true) } }
end

zero = [0, "i"].first
try("each_line 0") { File.open(PATH) { |f| f.each_line(zero, chomp: true) { |l| p l } } }
try("gets 0") { File.open(PATH) { |f| f.gets(zero, chomp: true) } }

io = [File.open(PATH), 1].first
sep = ["i", 2].first
try("boxed gets chomp") { io.gets(sep, chomp: true) }
try("boxed readlines chomp") { io.readlines(sep, chomp: true) }
io.rewind
args = ["i", 3]
try("boxed readlines splat") { io.readlines(*args, chomp: true) }
io.close
File.delete(PATH)
