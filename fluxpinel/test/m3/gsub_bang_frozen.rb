# gsub! on a frozen String raises FrozenError ahead of the TypeError of its replacement, and sub! after it
s = "abc".freeze
[nil, 1, :a, Object, "x", {}, ["x"]].each do |rep|
  [:gsub!, :sub!].each do |m|
    ["b", /b/, "zz"].each do |pat|
      p [m, pat, rep, s.send(m, pat, rep)]
    rescue FrozenError, TypeError => e
      p [m, pat, rep, e.class, e.message]
    end
  end
end
[:gsub!, :sub!].each do |m|
  ["b", /z/].each do |pat|
    p [m, pat, s.send(m, pat) { |x| p x; "y" }]
  rescue FrozenError, TypeError => e
    p [m, pat, e.class, e.message]
  end
end
begin
  s.sub!("zz") { "y" }
rescue FrozenError => e
  p e.receiver.equal?(s)
end
d = +"abab"
p d.gsub!("a", "c"), d.sub!("b", { "b" => "e" }), d.gsub!(/z/, "y"), d.sub!("c") { |x| x.upcase }, d
begin
  "abc".dup.gsub!("b", nil)
rescue TypeError => e
  puts e.message
end
# a to_str that freezes the String: gsub! has asked before, and a match raises when it writes
class Freezing
  def initialize(s, v) = (@s = s; @v = v)
  def to_str = (print "to_str "; @s.freeze; @v)
end
["q", "b", /q/, /b/, nil].each do |pat|
  %i[gsub! sub!].each do |m|
    t = +"abc"
    "a7" =~ /a(\d)/
    p [m, pat, t.send(m, pat, Freezing.new(t, "z")), $~ && $~[0]]
  rescue FrozenError, TypeError => e
    p [m, pat, e.class, t]
  end
end
["q", "b"].each do |v|
  t = +"abc"
  p t.gsub!(Freezing.new(t, v)) { |x| print x, " "; "y" }
rescue FrozenError => e
  p e.message
end
