# File class methods handed their arguments by a splat: the count is the list's, checked as CRuby does.
a = ["/tmp/../usr"]
p File.realdirpath(*a), File.realpath(*a), File.expand_path(*a), File.basename(*a), File.exist?(*a), File.directory?(*a)
b = ["x", "/usr"]
p File.realdirpath(*b), File.expand_path(*b), File.basename(*["a.rb", ".rb"]), File.extname(*["a.rb"]), File.dirname(*["/a/b/c", 2])
c = [File, 1].first
p c.realdirpath(*a)
begin
  File.realdirpath(*[])
rescue ArgumentError => e
  puts e.message
end
p File.readable_real?(*a), File.writable_real?(*["/nonexistent"]), File.executable_real?(*a)
def t
  yield
rescue ArgumentError => e
  e.message
end
p t { File.executable_real?(*[]) }, t { File.realdirpath(*b, "z") }
p t { Encoding.find }, t { Encoding.find("utf-8", 2) }, t { Encoding.compatible?("a") }, t { Encoding.list(1) }
def f(x) = x.find { |k| k == 2 }
p t { f([1, 2]) }, t { f(Encoding) }
