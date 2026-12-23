# The message of an arity error. With required keywords, CRuby adds all of
# them to the message, given or not.

def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class} #{e.message}"
end

def req(a, k:) = [a, k]
def opt(a, k: 1) = [a, k]
def many(a, b = 2, k:, j:, m: 3) = [a, b, k, j, m]
def rest(a, *r, k:) = [a, r, k]

t("one keyword") { req }
t("too many") { req(1, 2, k: 3) }
t("keyword given") { req(k: 1) }
t("optional keyword") { opt }
t("keywords") { many }
t("optional positional") { many(1, 2, 3, k: 1, j: 2) }
t("rest") { rest(k: 1) }
t("lambda") { ->(x, k:) { x }.call }
t("define_method") do
  Object.define_method(:dm) { |x, k:, j: 0| x }
  dm
end
t("missing keyword") { req(1) }
t("ok") { many(1, k: 2, j: 3) }

# builtin methods: CRuby's Method#arity, a fixed count or -1
p Array.method(:try_convert).arity, Integer.method(:sqrt).arity, Array.method(:new).arity
p [].method(:push).arity, [].method(:map).arity, 1.method(:+).arity, 1.method(:between?).arity
p "".method(:sub).arity, {}.method(:fetch).arity, method(:Integer).arity, method(:puts).arity
p String.instance_method(:upcase).arity, Comparable.instance_method(:clamp).arity
# a builtin whose parameters are optional or keywords stays -1, as CRuby's
p [].method(:clone).arity, Time.method(:now).arity, [].method(:entries).arity
p (1..2).method(:to_h).arity, proc {}.method(:===).arity
# a program's method of a builtin's subclass comes first
class ArityA < Array
  def clone(x) = x
  def first(a, b) = a
end
p ArityA.new.method(:clone).arity, ArityA.new.method(:first).arity, ArityA.instance_method(:clone).arity
p ArityA.new.method(:clone).call(7), ArityA.new.method(:clone).owner
