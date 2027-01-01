# spinel: gc-stress
# cycle, lazy and a bare zip on a boxed File walk its lines, as the other
# Enumerable methods do; and a typed File's blockless map or select read
# through with_index or with_object walks them too
require "tmpdir"
path = File.join(Dir.tmpdir, "sp_io_enum_czl_#{Process.pid}.txt")
File.write(path, "a\nb\nc\n")
def boxed(path) = [File.open(path), 1].first
p boxed(path).cycle.first(4)
p boxed(path).lazy.map(&:chomp).first(2)
p boxed(path).zip
p boxed(path).chunk { |l| l < "b" }.to_a
p File.open(path).map.with_index(1).to_a
p File.open(path).map.with_index { |l, i| "#{i}#{l}" }
p File.open(path).select.with_index { |l, i| i > 0 }
p File.open(path).map.with_object([]).to_a.size
p File.open(path).cycle.first(4)
p File.open(path).zip
[[1, 2], { a: 1 }, (1..3), nil, [3].each_slice(1)].each do |v|
  p v.zip
rescue NoMethodError => e
  p e.message
end
File.delete(path)
