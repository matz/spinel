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
def yield_to(h) = yield(**h)
def filled(k) = k.new.merge!({ a: 1, b: 2 })
[Plain, Sized].each { |k|
  puts "-- #{k} to compiled code"
  h = filled(k)
  PASSED.each { |m| t(m) { FxKeywords.send(m, h) } }
  DIRECT.each { |m| t("#{m} from the script") { FxKeywords.send(m, **h) } }
  t("h itself") { [h.class, h.keys] }
}
[Plain, Sized].each { |k|
  puts "-- an empty #{k}"
  (PASSED - %i[passed_only passed_last passed_pos passed_more]).each { |m| t(m) { FxKeywords.send(m, k.new) } }
  %i[size_of read class_of named only].each { |m| t("#{m} from the script") { FxKeywords.send(m, **k.new) } }
  t("no argument") { FxKeywords.last_of(1, **k.new) }
}
t("too few") { FxKeywords.pos(**Sized.new) }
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
puts "-- an empty one in the script"
def rest(*a, **k) = [a, k.class]
def none = 1
def list(*a) = a
class Counted < Hash; def size = 77; end
class Made; attr_reader :k; def initialize(**k) = @k = k; end
class Lost; def method_missing(n, *a, **k) = [n, a, k.class]; def respond_to_missing?(*) = true; end
h = Sized.new
t("all") { all(**h) }
t("rest") { rest(1, **h) }
t("none") { none(**h) }
t("list") { list(**h) }
t("dots") { dots(**h) }
t("anon") { anon(**h) }
t("super") { Bare.new.z(**h) }
t("super with a name") { Named.new.z(**Counted.new) }
t("new") { Made.new(**h).k.class }
t("method_missing") { Lost.new.gone(**h) }
t("send") { send(:all, **h) }
t("proc") { proc { |a, **k| [a, k.class] }.call(**h) }
t("yield") { def y(h) = yield(**h); y(h) { |**k| k.class } }
t("the call after it") { none(**h); [all, rest(2)] }
t("a call in the callee") { def inner(*) = all; inner(**h) }
puts "-- a Proc of compiled code"
[filled(Plain), Plain.new].each { |x|
  t("rest") { FxKeywords.taker.call(**x) }
  t("rest after one") { FxKeywords.taker.call(1, **x) }
  t("named") { FxKeywords.named_taker.call(**x) }
  t("as a block") { [1].each { |v| break yield_to(x, &FxKeywords.taker) } }
}
puts "-- the class has its own `method`"
class Asked < String
  def method(n) = "asked for #{n}"
end
class NotAsked < String; def own = 1; end
t("Asked") { FxHidden.size_method(Asked.new("abc")) }
t("NotAsked") { FxHidden.size_method(NotAsked.new("abc")) }
