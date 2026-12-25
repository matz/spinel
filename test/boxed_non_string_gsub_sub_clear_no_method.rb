# gsub and sub on a boxed receiver that is no String ran on its to_s, and clear answered a Symbol
def pick(a) = a[ARGV.size]
def t
  p yield
rescue NoMethodError => e
  p e.class
end
def rep = (puts "rep"; "b")
[5, 1.5, :abc, [1, 2], Object.new, nil, true].each do |x|
  v = pick([x, "x,y"])
  t { v&.gsub(/x/, "b") }
  t { v&.sub(/x/, "b") }
  t { v.gsub(/x/, rep) }
  t { v.sub("x", "b") }
  t { v&.gsub(/x/) { "b" } }
  t { v&.gsub(/x/, {"x" => "b"}) }
end
[:abc, false].each { |x| t { pick([x, "x"]).clear } }
s = pick([+"axa", 5])
t { s.gsub(/x/, rep) }
t { s&.sub(/x/, "b") }
t { s.clear }
p s

class Replacement
  def to_str
    puts :converted
    "b"
  end
end

def replacement
  puts :argument
  Replacement.new
end

def replace(value)
  p value.gsub(/a/, replacement)
rescue NoMethodError, TypeError => e
  p e.class
end

[1, "a"].each { |x| replace(x) }
