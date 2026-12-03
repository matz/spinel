# Symbol#match on a Symbol held in a value of more than one type matches
# against the Symbol's name.
s = [:abc, 1][0]
p s.match(/./)
p s.match(/./) { |m| m[0] }
p s.match(/b(c)/)[1]
p s.match(/a/, 1)
p s.match(/z/)
p s.match?(/b/), s =~ /c/

q = :hello
q = nil if ARGV.size > 99
p q.match(/l+/)

re = /c$/
re = nil if ARGV.size > 99
p s.match(re)

# a String in the same kind of value still matches as itself
t = ["xyz", :x][0]
p t.match(/y/)
p t.match(/y/) { |m| m.pre_match }
p $~[0]

# what has no match
begin
  [1, :a][0].match(/1/)
rescue NoMethodError => e
  p e.class
end
