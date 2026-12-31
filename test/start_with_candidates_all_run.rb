# Each candidate of String#start_with? and #end_with? runs, in order, before the first is compared.
def ef(x) = (puts "ef #{x}"; x)
p "abc".start_with?("a", ef("b"))
p "abc".end_with?("c", ef("b"))
p "abc".start_with?(ef("z"), ef("a"), ef("q"))
p "abc".start_with?(*["a", "b", "c", "d", "e", "f", "g", "h", ef("i")])
p(("abc".start_with?("a", raise("no")) rescue $!.message))
p "abc".start_with?(/b/, ef("ab"))
s = "abc"
p s.start_with?("a", (s = "zzz"; ef("b")))
p "abc".start_with?("x", "a")
v = [1, "a"][ARGV.size]
p(("abc".start_with?("a", v) rescue $!.class))
p(("abc".start_with?("x", v) rescue $!.class))
p "a#{ef(1)}".start_with?("b" + ef("c"), "a" + ef("1"))
n = ARGV.size
p(("abc".start_with?((1 / n; "z"), ef("a")) rescue $!.class))
p(("abc".end_with?(ef("q"), (1 / n; "z"), ef("c")) rescue $!.class))
/(a)/ =~ "a"
p "abc".start_with?($1, (/(b)/ =~ "b"; "z"))
/(c)/ =~ "c"
p "abc".end_with?($1, (/(b)/ =~ "b"; "z"))
/(c)/ =~ "c"
p "abc".end_with?((/(b)/ =~ "b"; "z"), $1)
p(("abc".start_with?($1, (1 / n; "z"), ef("a")) rescue $!.class))
