# A replacement String that is nil at run time is a TypeError for sub and
# gsub, with a String or a Regexp pattern
def get(x) = x
k = get(nil)
get("x")
m = ARGV.empty? ? nil : "z"
h = [nil, "z", 1]

s = +"banana"
[
  -> { s.sub("a", k) }, -> { s.gsub("a", k) }, -> { s.sub(/a/, k) }, -> { s.gsub(/a/, k) },
  -> { s.sub!("a", m) }, -> { s.gsub!("a", m) }, -> { s.sub!(/a/, m) }, -> { s.gsub!(/a/, m) },
  -> { s.sub("q", m) }, -> { s.gsub(/q/, m) }, -> { s.gsub(/#{get("a")}/, k) },
  -> { s.gsub(/a/, h[0]) }, -> { s.gsub("a", h[0]) },
].each do |f|
  p f.call
rescue TypeError => e
  puts e.message
end
p s
p s.gsub("a", h[1]), s.sub(/a/, get("y"))

# gsub! raises for the freeze before it converts its replacement
def rep(v) = (puts "rep"; v)
none = rep(nil)
rep("x")
fz = "banana".freeze
fz.gsub!("a", none) rescue p $!.class
fz.gsub!(/a/, rep(none)) rescue p $!.class
p((fz.gsub!(/a/, none) rescue $!.class))
fz.sub!("a", none) rescue p $!.class
