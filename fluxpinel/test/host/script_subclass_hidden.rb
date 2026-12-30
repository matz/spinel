# Compiled code that runs a builtin method of a script's object with no call that
# names it (docs/design.md, section 5.1): a pattern, dig, inject(:+), [*h], a
# block argument, a Method object, and a call on what dup makes. Where the class
# has its own method of the name, it is an error. The hash and the eql? of a key
# are those of the class, in compiled code and in the script.

def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
class PlainList < Array; def own = 1; end
class PlainMap < Hash; def own = 1; end
class PlainText < String; def own = 1; end
FORMS = { first_of: :list, a_of: :map, dug: :list, folded: :lists, pairs: :map, each_of: :list,
          dup_size: :text, clone_size: :text, minus_size: :text, size_method: :text, dup_list: :list }
def args(kind, k)
  case kind
  when :list then k.new([1, 2])
  when :lists then [k.new([1]), k.new([2])]
  when :map then k.new.merge!({ a: 1, 0 => 2 })
  when :text then k.new("abc")
  end
end
puts "-- no method of the class is one of these"
FORMS.each { |f, kind| k = { list: PlainList, lists: PlainList, map: PlainMap, text: PlainText }[kind]
  t(f) { r = FxHidden.send(f, args(kind, k)); [r.class, r] } }
puts "-- the class has the method"
class List < Array
  def deconstruct = [7, 8]
  def dig(*) = 9
  def +(o) = 10
  def each = 11
  def to_proc = proc { 12 }
end
class Map < Hash
  def deconstruct_keys(_) = { a: 13 }
  def to_a = [14]
end
class Text < String
  def size = 15
end
FORMS.each { |f, kind| next if f == :dup_list
  k = { list: List, lists: List, map: Map, text: Text }[kind]
  t(f) { FxHidden.send(f, args(kind, k)) } }
t("mapped") { FxHidden.mapped(List.new) }
puts "-- the script itself"
def pat(x)
  case x
  in [a, *] then a
  in { a: } then a
  else nil
  end
end
t("pattern") { [pat(List.new([1])), pat(Map.new), pat(PlainList.new([1])), pat(PlainMap.new.merge!({ a: 2 }))] }
puts "-- a String among Strings"
class SameText < String; def eql?(o) = true; end
class LessText < String; def <=>(o) = -1; end
%i[text_key text_uniq text_minus text_max text_minmax].each { |m|
  [PlainText, SameText, LessText].each { |c| t("#{m} #{c}") { FxHidden.send(m, c.new("abc")) } }
}
t("text_key other") { FxHidden.text_key(SameText.new("x")) }
puts "-- keys"
class Same < Array
  def hash = 1
  def eql?(o) = o.is_a?(Array)
end
class SameMap < Hash
  def hash = 1
  def eql?(o) = o.is_a?(Hash)
end
class Super < Array
  def hash = super + 1
  def eql?(o) = super
end
class Bad < Array; def hash = nil; end
class None < Array; undef hash; end
[Same, Super].each { |c|
  a, b, d = c.new([1]), c.new([2]), c.new([1])
  t("#{c} key") { [FxHidden.key(a, b), FxHidden.key(a, d), { a => 1 }[b], { a => 1 }[d], { a => 1 }[[1]]] }
  t("#{c} uniq") { [FxHidden.uniq(a, b), FxHidden.uniq(a, d), [a, b].uniq.size, [a, d].uniq.size] }
  t("#{c} nested") { [{ [a] => 1 }[[b]], { [a] => 1 }[[d]], [a].hash == [d].hash] }
}
t("SameMap") { a, b = SameMap.new, SameMap.new.merge!({ a: 1 }); [{ a => 1 }[b], [a, b].uniq.size, FxHidden.key(a, b)] }
t("Bad") { { Bad.new => 1 }.size }
t("None") { { None.new => 1 }.size }
