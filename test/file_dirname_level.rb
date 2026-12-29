# File.dirname(path, level): the parent level times. The parent of "/" and of
# "." is itself, and a negative level raises.
p File.dirname("/a/b/c/d", 2), File.dirname("/a/b", 5), File.dirname("a/b/c", 1), File.dirname("a/b/c", 0)
p File.dirname("a//b//c", 2), File.dirname("a/b", 1_000_000_000), File.dirname("a//", 0)
level = 3
p File.dirname("/x/y/z/w.rb", level)
begin
  File.dirname("a", level - 4)
rescue ArgumentError => e
  puts e.message
end
p File.dirname("", 0), File.dirname("///a/b", 0)
p File.dirname("/a/b", 1_000_000_000)
begin
  File.dirname("a\0b", 0)
rescue ArgumentError => e
  puts e.message
end

# level 0 keeps a binary argument's encoding
p File.dirname("///a".b, 0).encoding, File.dirname("".b, 0).encoding
