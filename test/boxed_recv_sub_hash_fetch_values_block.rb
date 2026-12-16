# sub/gsub with a String pattern and a Hash replacement, and
# fetch_values with a block, on a receiver of more than one type.
s = "hello"
s = 1 if ARGV.size > 99
p((s.sub("l", "l" => "X") rescue $!.message))
p((s.gsub("l", "l" => "X") rescue $!.message))
p((s.sub(/l/, "l" => "X") rescue $!.message))
t = ["hello", []][0]
p t.sub("l", "l" => "X")
p t.gsub("l", "l" => 1)
u = "hello"
p u.sub("l", "l" => "X")
a = [10, 20]
a = nil if ARGV.size > 99
p((a.fetch_values(0, 4) { |i| [i] } rescue $!.message))
p((a.fetch_values(0, -1) { |i| i * 2 } rescue $!.message))
b = [10, "x"]
b = "s" if ARGV.size > 99
p((b.fetch_values(1, 5) { |i| i.to_s } rescue $!.message))
p((b.fetch_values(1) rescue $!.message))
h = {a: 1}
h = [1] if ARGV.size > 99
p((h.fetch_values(:a, :z) { |k| k.to_s } rescue $!.message))
p(([1, 2].fetch_values(0, 5) { |i| -i }))
