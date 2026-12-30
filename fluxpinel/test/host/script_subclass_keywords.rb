# `**h` of an object of a script's subclass of Hash (docs/design.md, section 5.1).
# The keywords are a copy of h, of the class of h, as in CRuby: `**k` answers for
# that class, and where the class has its own method of the name that compiled code
# calls, it is an error. `{ **h }` and keywords of more than `**h` are a plain Hash.

def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
class Plain < Hash; def own = 1; end
class Sized < Hash
  def size = 99
  def initialize_copy(o) = raise("no copy of the script's runs")
end
PASSED = %i[passed passed_read passed_class passed_named passed_only passed_last passed_pos passed_more passed_sent
            passed_anon passed_block written]
DIRECT = %i[size_of read class_of named only last_of pos]
def filled(k) = k.new.merge!({ a: 1, b: 2 })
[Plain, Sized].each { |k|
  puts "-- #{k} to compiled code"
  h = filled(k)
  PASSED.each { |m| t(m) { FxKeywords.send(m, h) } }
  DIRECT.each { |m| t("#{m} from the script") { FxKeywords.send(m, **h) } }
  t("h itself") { [h.class, h.keys] }
}
puts "-- in the script alone"
def all(**k) = [k.class, k.size, k.keys]
def some(a: 0, **k) = [a, k.class, k.size, k.keys]
def anon(**) = all(**)
def dots(...) = all(...)
class Up; def z(**k) = [k.class, k.size, k.keys]; end
class Bare < Up; def z(**k) = super; end
class Named < Up; def z(a: 0, **k) = super; end
[Plain, Sized].each { |c| h = filled(c)
  t("all") { all(**h) }
  t("some") { some(**h) }
  t("anon") { anon(**h) }
  t("dots") { dots(**h) }
  t("more") { all(c: 1, **h) }
  t("two") { all(**h, **{}) }
  t("literal") { { **h }.class }
  t("super") { Bare.new.z(**h) }
  t("super with a name") { Named.new.z(**h) }
  t("proc") { proc { |**k| [k.class, k.size] }.call(**h) }
  t("lambda") { ->(a: 0, **k) { [k.class, k.size] }.call(**h) }
  t("send") { send(:all, **h) }
  t("Method") { method(:all).call(**h) }
  t("a store in k") { r = ->(**k) { k[:z] = 1; k.keys }.call(**h); [r, h.keys] } }
puts "-- the class has its own `method`"
class Asked < String
  def method(n) = "asked for #{n}"
end
class NotAsked < String; def own = 1; end
t("Asked") { FxHidden.size_method(Asked.new("abc")) }
t("NotAsked") { FxHidden.size_method(NotAsked.new("abc")) }
