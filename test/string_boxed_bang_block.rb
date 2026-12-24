# sub! and gsub! with a block on a box that holds no String raise before the block runs
def t
  p yield
rescue NoMethodError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end
def arg(x) = (puts "arg"; x)
[[nil, "abcb".dup], [5, "abcb".dup]].each do |a|
  x = a.first
  t { x.sub!("b") { |q| q } }
  t { x.gsub!("b") { |q| puts "block"; q } }
  t { x.gsub!(arg("b")) { |q| q } }
  t { x.sub!(/b/) { |q| q } }
  t { x.gsub!(/b/) { |q| q } }
end
s = ["abcb".dup, 1][0]
t { s.gsub!("b") { |q| q.upcase } }
t { s.sub!(arg("a")) { |q| q.upcase } }
t { s.sub!("z") { |q| q } }
p s
f = ["abcb".dup.freeze, 1][0]
t { f.gsub!("b") { |q| puts "block"; q } }
t { f.gsub!(arg("z")) { |q| q } }
