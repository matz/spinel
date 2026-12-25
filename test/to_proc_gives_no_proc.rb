# A #to_proc which gives no Proc raises TypeError naming the class of the converted object
class Num; def to_proc = 1; end
class Str; def to_proc = "s"; end
class Non; def to_proc = nil; end
class Meth; def to_proc = method(:p); end
class Good; def to_proc = proc { |x| x.to_i * 2 }; end
class Priv
  private
  def to_proc = 1.5
end
def t
  yield
rescue TypeError => e
  p e.message
end
def f(&b) = b
t { proc(&Num.new) }
t { lambda(&Str.new) }
t { [1].map(&Non.new) }
t { [1].each(&Meth.new) }
t { Proc.new(&Num.new) }
t { f(&Priv.new) }
x = Str.new
t { f(&x) }
t { x&.tap { f(&x) } }
p [1, 2].map(&Good.new)
p f(&Good.new).call(4)
def pick(a) = a ? Num.new : nil
p t { f(&pick(false)) }
t { f(&pick(true)) }
def arg = (puts "arg"; 1)
def g(a, &b) = a
t { g(arg, &Num.new) }
