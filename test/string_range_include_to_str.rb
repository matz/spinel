# Range#include? and member? of a Range of Strings ask an object for its
# to_str, as a String argument of any other method does.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError, ArgumentError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Named
  def initialize(s) = @s = s
  def to_str
    puts "to_str"
    @s + ""
  end
end
class Num; def to_str = 1; end
class Nothing; def to_str = nil; end
class Plain; end
class Quiet; def to_str = "b"; end
class Str < String; end
class Fails; def to_str = raise(ArgumentError, "no text"); end
t("include") { ("a".."c").include?(Named.new("b")) }
t("member") { ("a".."c").member?(Named.new("b")) }
t("outside") { ("a".."c").include?(Named.new("d")) }
t("between") { ("a".."c").include?(Named.new("bb")) }
t("last excluded") { ("a"..."b").include?(Named.new("b")) }
t("long") { ("a".."zz").include?(Named.new("cd")) }
t("digits") { ("08".."11").include?(Named.new("10")) }
t("not a String") { ("a".."c").include?(Num.new) }
t("nil") { ("a".."c").include?(Nothing.new) }
t("no to_str") { ("a".."c").include?(Plain.new) }
t("raises") { ("a".."c").include?(Fails.new) }
t("String subclass") { ("a".."c").include?(Str.new("b")) }
t("endless") { ("a"..).include?(Named.new("b")) }
t("beginless") { (.."c").include?(Named.new("b")) }
t("Symbols") { (:a..:c).include?(Named.new("b")) }
t("local") { r = ("a".."c"); o = Named.new("b"); [r.include?(o), r.member?(o)] }
t("===, cover?") { r = ("a".."c"); o = Quiet.new; [r === o, r.cover?(o)] }
t("any kind") { [Named.new("b"), "c", :b, 1, nil, [], Plain.new].map { |o| ("a".."c").include?(o) } }
t("any Range") { [("a".."c"), (1..3)].map { |r| r.include?(Named.new("b")) } }
t("made there") { ("a" + "a"..."a" + "d").include?(Named.new("a" + "b")) }
