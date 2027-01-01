b = ["c"]
a = ["/a"]
p File.expand_path(*b, *a)
p File.absolute_path(*b, *a)

def parts(label, values)
  puts label
  values
end

p File.expand_path(*parts("file", ["x"]), *parts("empty", []), *parts("base", ["/dir"]))
p File.expand_path(*[], "/a/../b", *[])
p File.expand_path(*["/tmp/./a"], *[])
begin
  File.expand_path(*[], *[])
rescue ArgumentError => e
  puts e.message
end
begin
  File.expand_path(*["a", "b"], *["c"])
rescue ArgumentError => e
  puts e.message
end

def go(a, b)
  p File.expand_path(*a, *b)
rescue ArgumentError, TypeError => e
  p e.class
end
go(["q"], ["/base"])
go([], ["/base"])
go(["q"], ["/base", "extra"])
go([], [])
go([nil], ["/base"])
