# rand(x) as a statement, its value unused, with x a value that may hold a
# non-finite Float or another kind: it raises as the value form does.
n = 0.0 / 0.0
x = n
x = "s" if ARGV.size > 99
begin
  rand(x)
  puts "no raise"
rescue FloatDomainError => e
  puts e.message
end
def try
  yield
  puts "no raise"
rescue FloatDomainError, TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
[0.0 / 0.0, 1.0 / 0, -1.0 / 0, "s", 5, 2.5, nil, 1..3].each do |v|
  x = v
  try { rand(x); nil }
end
f = -1.0 / 0
try { rand(f); nil }
g = 1.0 / 0
try { rand(g); nil }
