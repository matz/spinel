# What compiled code answers when it asks an object of a script's class for its
# class (docs/design.md, section 5.1). The answers are those of CRuby, but for
# the NotImplementedError ones: a parameter that is a copy has no class of the
# script, so a question whose answer would differ is an error.

class Stack < Array
  include Comparable
  attr_accessor :v
  def top = last
end
class Conf < Hash; attr_accessor :v; end
class Name < String; attr_accessor :v; end
class Moment < Time; attr_accessor :v; end
class Plain; attr_accessor :v; end
class Under < Plain; end
def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
def with(o) = (o.v = 7; o)
s = with(Stack.new([1, 2]))
puts "-- a copy"
%i[arr responds responds_top comparable chosen chosen_by tags named via copied field total].each { |m|
  t(m) { FxAsks.send(m, s) }
  t("#{m} to_a") { FxAsks.send(m, s.to_a) }
}
puts "-- the object, of a static type"
n = with(Name.new("ab"))
t("text") { FxAsks.text(n) }
t("text plain") { FxAsks.text(+"ab") }
t("text_dup") { d = FxAsks.text_dup(n); [d.class, d, d.v, d.equal?(n)] }
m = with(Stack.new([1, "a", nil]))
t("mixed") { FxAsks.mixed(m) }
t("mixed plain") { FxAsks.mixed([1, "a", nil]) }
class Tagged < String; include FxTag; include Enumerable; end
class Row < Array; include FxTag; end
t("text_tags") { [Tagged.new("a"), n, +"a"].map { |x| FxAsks.text_tags(x) } }
t("mixed_tags") { [Row.new([1, "a"]), m, [1, "a"]].map { |x| FxAsks.mixed_tags(x) } }
t("mixed_dup") { d = FxAsks.mixed_dup(m); d << 3; [d.class, d, d.v, m] }
puts "-- the object, boxed"
[s, with(Conf.new), n, with(Moment.at(0)), with(Plain.new), with(Under.new), [1], { a: 1 }, "a".dup, 1, nil].each { |x|
  t(x.class) { FxAsks.any(x) }
  t("#{x.class} dup") { FxAsks.any_dup(x).class }
  t("#{x.class} isa") { [x.class, Array, Hash, String, Time, Plain, Object, Comparable].map { |k| FxAsks.isa(x, k).map { |b| b ? 1 : 0 }.join } }
}
t("set") { o = Plain.new; [FxAsks.set(o, 5), o.instance_variable_get(:@w), o.instance_variables] }
t("set array") { o = Stack.new; [FxAsks.set(o, 5), o.instance_variable_get(:@w), o.instance_variables] }
t("set frozen") { (FxAsks.set(Plain.new.freeze, 5)) rescue $!.class }
t("set frozen array") { (FxAsks.set(Stack.new.freeze, 5)) rescue $!.class }
c = Class.new(Stack)
t("anonymous") { FxAsks.any(c.new)[1] }
