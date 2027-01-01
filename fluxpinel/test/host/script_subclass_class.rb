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
class Bare < Array; end
class Sized < Array; def size = super; end
class Hidden < Array; private :size; end
class Missing < Array; def respond_to_missing?(n, p) = n == :nothing; end
%i[arr responds responds_top comparable chosen chosen_by tags exact not_hash sent sent_to fields field? named via copied field total].each { |m|
  t(m) { FxAsks.send(m, s) }
  t("#{m} to_a") { FxAsks.send(m, s.to_a) }
  t("#{m} Bare") { FxAsks.send(m, Bare.new([1, 2])) }
}
class Marked < Array; include FxTag; end
t("tags Marked") { FxAsks.tags(Marked.new) }
t("sent Sized") { FxAsks.sent(Sized.new) }
[Sized, Hidden, Missing].each { |c| t("responds #{c}") { FxAsks.responds(c.new) } }
[Array, Hash, Comparable, FxTag, Bare, Stack].each { |k|
  t("kind #{k}") { FxAsks.kind(Bare.new, k) }
  t("kind_when #{k}") { FxAsks.kind_when(Bare.new, k) }
}
t("kind_when 1") { FxAsks.kind_when(Bare.new, 1) }
t("kind_later") { FxAsks.kind_later(Bare.new, Array) }
t("responds_any") { FxAsks.responds_any(s, :size) }
t("responds_any Bare") { FxAsks.responds_any(Bare.new, :size) }
class NoKey < KeyError; end
class NoName < NameError; end
[Bare.new, s, NoKey.new, NoName.new, KeyError.new, 1].each { |x| t("exc_readers #{x.class}") { FxAsks.exc_readers(x) } }
[Bare, Bare.new, Stack, Comparable, NoKey, NoName.new("m")].each { |x| t("raised #{x.class}") { FxAsks.raised(x) } }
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
t("title_class") { FxAsks.title_class(n) }
t("title_class plain") { FxAsks.title_class(+"a") }
t("title_class_held") { FxAsks.title_class_held(n) }
h = with(Conf.new.merge!("a" => 1, b: "x"))
k = FxKept.new(m, h, n)
t("kept") { [k.list, k.pairs, k.text].map { |d| [d.class, d, d.v] } }
k = FxKept.new([1, "a", nil], { "a" => 1, b: "x" }, +"ab")
t("kept plain") { [k.list, k.pairs, k.text].map { |d| [d.class, d] } }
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
