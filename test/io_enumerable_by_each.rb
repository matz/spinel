# Enumerable's methods on a File walk the lines its each reads from where
# the handle is, on a typed handle and on a boxed one
require "tmpdir"
path = File.join(Dir.tmpdir, "sp_io_enum_#{Process.pid}.txt")
File.write(path, "a\nb\nc\n")
def typed(path) = File.open(path)
def boxed(path) = [File.open(path), 1].first

f = typed(path)
p f.select { |l| l != "b\n" }
p typed(path).reject { |l| l != "b\n" }
p typed(path).sort_by { |l| -l.ord }
p typed(path).to_h { |l| [l, 1] }
p typed(path).sum { |l| l.size }
p typed(path).zip([1, 2, 3])
typed(path).each_slice(2) { |x| p x }
typed(path).each_cons(2) { |x| p x }
p typed(path).map(&:size), typed(path).min, typed(path).count, typed(path).first(2)
p typed(path).each_slice(2).to_a, typed(path).lazy.map(&:size).first(2)
p typed(path).inject(:+), typed(path).tally, typed(path).grep(/b/)

b = boxed(path)
p b.select { |l| l != "b\n" }
p boxed(path).reject { |l| l != "b\n" }
p boxed(path).sort_by { |l| -l.ord }
p boxed(path).to_h { |l| [l, 1] }
p boxed(path).sum { |l| l.size }
p boxed(path).zip([1, 2, 3])
boxed(path).each_slice(2) { |x| p x }
boxed(path).each_cons(2) { |x| p x }
p boxed(path).min, boxed(path).max, boxed(path).entries, boxed(path).find_index("b\n")

# from where the handle is, and only as far as the walk reads
g = typed(path); g.gets
p g.select { true }, g.gets
h = boxed(path); h.gets
p h.reject { false }, h.gets
k = typed(path)
p k.first, k.gets
m = boxed(path)
p m.find_index("b\n"), m.gets

st = File.stat(path)
begin
  st.map { |x| x }
rescue NoMethodError => e
  p e.message
end
File.delete(path)
