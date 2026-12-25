# spinel: gc-stress
# NoMethodError#args of a private or a protected method's refusal lists the
# arguments of the call, evaluated in order, and is empty without any.
def t(label)
  yield
  puts "#{label}: none"
rescue NoMethodError => e
  puts "#{label}: #{e.message} #{e.name.inspect} #{e.args.inspect}"
end

def top(*a) = a

class P
  def pub = 1
  private def s = 1
  private def s1(*a, **k) = a
  private def [](i) = i
  private def +(o) = o
  private def yy(*a) = yield(a)
  private attr_accessor :w
  protected def prot(*a) = a
  attr_reader :r, :n
  private attr_writer :r, :n
  def own(x) = public_send(:s1, x, k: 1)
  def call_below(o, x) = o.below(x)
  def set_below(o, x) = (o.v = x)
  def or_below(o, x) = (o.v ||= x)
end

class R < P
  attr_reader :v
  protected attr_writer :v
  protected def below(x) = x
end

class NilClass
  protected def np(*a) = a
end

class K
  def np(*a) = :k
  def top(*a) = :k
end

def arg(x) = (puts "arg #{x}"; x)
def pick(f) = f ? K.new : nil

o = P.new
s = "a" + "b"
rest = [1, "z"]
opts = { k: 1 }

# a receiver of a known class
t("none") { o.s }
t("one") { o.s1(5) }
t("order") { o.s1(arg(1), arg("two"), nil, [1, s], 2.5, 2**70) }
t("keywords") { o.s1(1, k: arg(2)) }
t("splat") { o.s1(0, *rest, 9) }
t("double splat") { o.s1(**opts) }
t("empty double splat") { o.s1(1, **{}) }
t("block") { o.yy(arg(3)) { |x| x } }
t("block pass") { o.yy(4, &:to_s) }
t("index") { o[3] }
t("operator") { o + s }
t("reader") { o.w }
t("writer") { o.w = s + "c" }
t("multiple") { o.w, _ = 1, 2 }
t("protected") { o.prot }
t("protected one") { o.prot(7) }
t("safe navigation") { o&.s1(8) }
t("public_send") { o.public_send(:s1, 4) }
t("own public_send") { o.own(s + "d") }
t("subclass") { R.new.s1(6) }
t("rescued argument") { o.s1((o.s1(1) rescue 5)) }

# both halves of a conditional assignment
t("or reader") { o.w ||= 1 }
t("or writer") { o.r ||= s + "e" }
t("or nil") { o.n ||= nil }

# a protected method that the class of self decides at run time
t("below") { o.call_below(R.new, s + "f") }
t("set below") { o.set_below(R.new, s + "g") }
t("or below") { o.or_below(R.new, s + "h") }
p R.new.call_below(R.new, 3)

# a receiver whose class the run tells
[o, R.new].each do |x|
  y = [x, 1, nil][0]
  t("boxed none") { y.s }
  t("boxed one") { y.s1(s + "i") }
  t("boxed order") { y.s1(arg(1), 2.5, nil, [3], s) }
  t("boxed keywords") { y.s1(k: arg(3)) }
  t("boxed splat") { y.s1(*rest, k: 2) }
  t("boxed double splat") { y.s1(**opts) }
  t("boxed writer") { y.w = s + "j" }
  t("boxed nil") { y.w = nil }
  t("boxed multiple") { y.w, _ = s + "k", 2 }
  t("boxed protected") { y.prot(2) }
  t("boxed top level") { y.top(6) }
  %w[s1 prot].each do |n|
    t("computed") { y.public_send(n + "") }
    t("computed one") { y.public_send(n + "", s + "l", [1]) }
  end
end

# a receiver that is nil
z = pick(s.size > 5)
t("nil none") { z.np }
t("nil one") { z.np(s + "m", 1) }
t("nil splat") { z.np(*rest, k: 2) }
t("nil top level") { z.top(s + "n") }

# the receiver and the value held by a temporary alone while the list is made (run under GC stress)
class NoAccessor; end

class PrivateAccessor
  private attr_accessor :w
end

class PrivateWriter
  attr_reader :w
  private attr_writer :w
end

class PrivateCall
  private def m(*a) = a
end

class OpenCall
  attr_accessor :w
  def m(*a) = a
end

def pick(i) = i.even? ? PrivateCall.new : OpenCall.new

def refused_args
  yield
  nil
rescue NoMethodError => e
  [e.name, e.args, e.receiver.class]
end

p Array.new(30) { refused_args { NoAccessor.new.w ||= 1 } }.uniq
p Array.new(30) { refused_args { NoAccessor.new.w &&= 1 } }.uniq
p Array.new(30) { refused_args { PrivateAccessor.new.w ||= 1 } }.uniq
p Array.new(30) { refused_args { PrivateWriter.new.w ||= "v" * 3 } }.uniq
p Array.new(30) { refused_args { PrivateWriter.new.w = "v" * 3 } }.uniq
p Array.new(30) { refused_args { PrivateWriter.new&.w = "v" * 3 } }.uniq
p Array.new(30) { |i| refused_args { pick(i).m("a" * 2, ["b" * 2]) } }.uniq
p Array.new(30) { refused_args { PrivateCall.new.public_send(:m, "a" * 2) } }.uniq
