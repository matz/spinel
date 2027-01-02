# The parts of a path: the separators a path starts with are one, a part has
# the encoding of the path, and a null byte raises ArgumentError.
["//a", "//a/b", "///a///b", "//a/b/c", "//a/", "//", "a//b"].each do |s|
  p [File.dirname(s), File.basename(s), File.split(s), File.dirname(s, 2)]
end

[Encoding::US_ASCII, Encoding::BINARY, Encoding::UTF_8].each do |e|
  ["a/b.rb", "b.rb", "/b.rb"].each do |s|
    x = s.dup.force_encoding(e)
    p [File.dirname(x), File.dirname(x, 2), File.dirname(x, 0)].map(&:encoding)
    p [File.basename(x), File.basename(x, ".rb"), File.basename(x, ".*"), File.extname(x)].map(&:encoding)
    p File.split(x).map(&:encoding)
  end
end
b = "d\xFF/e\xFE.rb".b
p File.dirname(b), File.basename(b), File.extname(b), File.basename(b).encoding
p File.dirname("é/ü.rb"), File.basename("é/ü.rb", ".rb"), File.dirname("é/ü.rb").encoding
p File.join(File.dirname("a/b".b), "é")

def try
  p yield
rescue ArgumentError => e
  puts e.message
end
["a\0/b", "a/b\0", "\0"].each do |s|
  try { File.dirname(s) }
  try { File.dirname(s, 2) }
  try { File.basename(s) }
  try { File.basename(s, ".rb") }
  try { File.extname(s) }
  try { File.split(s) }
end
try { File.basename("a.rb", "\0") }
