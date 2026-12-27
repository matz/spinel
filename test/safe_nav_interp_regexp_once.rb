# The `#{}` of an interpolated regexp passed to a `&.` call runs once
def n(x) = (puts("interp #{x}"); x)
def get(x) = x
s = get(+"banana")
get(nil)
p s&.gsub(/#{n("a")}/, "x")
p s&.sub(/#{n("a")}/, "x")
p s&.gsub(/#{n("a")}/) { "y" }
p s&.sub(/#{n("a")}/) { "y" }
p s&.gsub(/#{n("a")}/, "a" => "z")
p s&.scan(/#{n("a")}/)
p s&.split(/#{n("n")}/)
p s&.index(/#{n("n")}/)
p s&.rindex(/#{n("n")}/)
p s&.match?(/#{n("n")}/)
p s&.match(/#{n("n")}/)
p s&.partition(/#{n("n")}/)
p s&.count("a"), s&.slice(/#{n("n.")}/)
p s&.start_with?(/#{n("b")}/)
p s&.gsub!(/#{n("a")}/, "o")
p s&.sub!(/#{n("o")}/, "a")
t = ARGV.empty? ? +"banana" : nil
p t&.gsub(/#{n("a")}/, "x"), t&.sub(/#{n("a")}/, "x")
u = [+"banana", 1][0]
p u&.gsub(/#{n("a")}/, "x"), u&.sub(/#{n("a")}/, "x")
v = ARGV.empty? ? nil : +"banana"
p v&.gsub(/#{n("a")}/, "x"), v&.sub(/#{n("a")}/, "x")
