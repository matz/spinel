# v !~ r and v =~ r with v read out of a mixed Array: a receiver with no =~
# (an Integer, a Float, true, an Array, a Hash) raises NoMethodError.
RE = /a/
v = [1, "s"][0]
r = RE
r = "x" if ARGV.size > 99
begin
  p v !~ r
rescue NoMethodError
  puts "NoMethodError"
end
begin
  p v !~ RE
rescue NoMethodError
  puts "NoMethodError"
end
def t
  p yield
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end
r = RE
r = "x" if ARGV.size > 99
[1, 2.5, true, [1], {a: 1}, nil, "cat", :bat, 10**20].each do |v0|
  v = [v0, "s"][0]
  t { v !~ r }
  t { v =~ r }
  t { v !~ RE }
end
v = [1, "s"][0]
t { v !~ (puts("arg"); r) }
