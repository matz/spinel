# A splatted call evaluates its receiver, its splat and its `&` argument in CRuby's order, and
# Method#parameters keeps a written parameter named like a generated one
def x(v) = (p(:expr); v)
begin; "x".chomp(*[1,2], &x(true)); rescue => e; p e.class; end
def a = [1, 2]
def target(*a) = a
def m(__fwdb_user, ...) = target(...)
p m(1, 2)
p method(:m).parameters
log = []
def opts(log) = (log << :opts; [])
p((log << :recv; "a").upcase(*opts(log)))
p log
# a variable's String is read after the splat, which may change it
x = +"ab"
p x.upcase(*(x << "Q"; []))
x = +"ab"
p x.downcase!(*(x = +"zz"; []))
def t
  p yield
rescue ArgumentError, TypeError => e
  puts e.class
end
def s(x) = x
a = [1, 2, 3, 4]
t { v = 5; "xabc".chomp(*s(a), &v) }
def f(a, &b) = (b = true; "x".chomp(*a, &b))
t { f([1, 2]) }
t { f([]) }
# the receiver is the object taken before the splat, its bytes read after it
y = +"ab"
p y.upcase(*(y << "Q"; [])), y
y = +"ab"
p y.upcase(*(y = +"zz"; [])), y
$g = +"ab"
p $g.upcase(*($g << "Q"; [])), $g
$g = +"ab"
p $g.upcase(*($g = +"zz"; [])), $g
def iv
  @i = +"ab"
  p @i.upcase(*(@i << "Q"; [])), @i
  @i = +"ab"
  p @i.upcase(*(@i = +"zz"; [])), @i
end
iv
K = +"ab"
p K.upcase(*(K << "Q"; [])), K
# a receiver that is an expression giving an existing String sees a change in place, and keeps that String
# where the splat rebinds the variable
def mk(x) = x
class Box; attr_reader :s; def initialize(s) = @s = s; end
z = +"aB"; p z.itself.upcase(*(z << "Q"; [])), z
z = +"aB"; p mk(z).downcase(*(z << "Q"; [])), z
z = +"aB"; p((z ? z : "n").swapcase(*(z << "Q"; [])), z)
z = +"aB"; p((1; z).capitalize(*(z.replace("qr"); [])), z)
h = Box.new(+"aB"); p h.s.upcase(*(h.s << "Q"; [])), h.s
z = +"aB"; p mk(z).upcase!(*(z << "Q"; [])), z
z = +"ab"; p z.upcase!(*(z = +"zz"; [])), z
# defined? reads the call's own shape, and a literal nil receiver runs its splat before the NoMethodError
x = +"a"
none = []
p defined?(x.upcase(*none)), defined?(@q.upcase(*none)), defined?(zork.upcase(*none))
def os = (puts "os"; [])
begin
  nil.upcase!(*os)
rescue NoMethodError => e
  p e.class
end
