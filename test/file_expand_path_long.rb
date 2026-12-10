# File.expand_path keeps a path longer than 4000 bytes whole, and a `..`
# past 1024 kept segments pops the last one, as CRuby does: the expansion
# is built on the heap, with no fixed-size buffer or segment table.
long = "/" + ("d" * 3000) + "/" + ("e" * 3000)
puts File.expand_path(long) == long
puts File.expand_path(long + "/..") == "/" + ("d" * 3000)
puts File.expand_path("e" * 3000, "/" + ("d" * 3000)) == long
puts File.expand_path("/" + ("a/" * 1100) + ("../" * 500)) == "/" + (["a"] * 600).join("/")
puts File.expand_path(("a/" * 1500) + ("../" * 1499), "/r") == "/r/a"

# Messages formatted past the formatter's stack buffer come out whole.
[10, 300, 5000, 300, 10].each do |n|
  begin
    Integer("z" * n)
  rescue ArgumentError => e
    puts e.message.size
    puts e.message.end_with?("z\"")
  end
end
