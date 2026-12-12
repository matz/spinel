# A Symbol or a Hash a method answers from a boxed slot (the method also
# answers other kinds) converts to a proc as CRuby converts it: to_proc
# makes the Symbol's or the Hash's proc, and `&` passes it as the block.
# The walk for the Symbols such a value can hold stopped at the call, and
# a boxed Hash had no to_proc, so both raised NoMethodError.
def ident(v) = v
ident(1)

p ident(:upcase).to_proc.call("q")
p ["q", "r"].map(&ident(:upcase))

h = ident({a: 1, b: 2})
p h.to_proc.call(:a)
p h.to_proc.lambda?
p [:a, :b, :c].map(&ident({a: 1, b: 2}))
p [:b].map(&h)

def first_key = yield(:a)
p first_key(&ident({a: 3}))

# a super's arguments run ahead of its block expression, which now also
# makes the Symbol's proc
$log = []
def logged(x) = ($log << x; x)
class Base; def run(a) = yield(a); end
class Derived < Base; def run(a) = super(logged(a), &[logged(2), :to_s][1]); end
p Derived.new.run(1), $log
