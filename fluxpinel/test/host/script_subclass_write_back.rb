# Compiled code changes a String or an Array in place, read from a slot that
# may hold either: a script's class under them that has a method of the name is
# an error, as compiled code would not call it, and any other object is changed.
def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
t("warm") { FxJoined.warm }
class Name < String; end
class Stack < Array; end
[+"ab", [1, 2], Name.new("ab"), Stack.new([1, 2])].each { |x|
  j = FxJoined.new
  j.put("k", x)
  v = x.is_a?(Array) ? ["v"] : "v"
  t("one #{x.class}") { [j.one("k", v), x, j.kept["k"].equal?(x)] }
  t("chosen #{x.class}") { [j.chosen("k", v), x] }
  t("pushed #{x.class}") { [j.pushed("k", "p"), x] }
  t("ahead #{x.class}") { [j.ahead("k", "h"), x] }
  t("replaced #{x.class}") { [j.replaced("k", v), x, x.class, j.kept["k"].equal?(x)] }
}
t("frozen") { j = FxJoined.new; j.put("k", "ab".freeze); j.one("k", "c") }
t("code") { j = FxJoined.new; [j.one("text", 98), j.kept["text"]] }
