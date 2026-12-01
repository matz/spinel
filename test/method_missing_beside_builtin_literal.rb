# One parameter receives a builtin literal at one call and an instance of a
# class with method_missing at another. A method the builtin defines runs on
# the literal, and method_missing runs on the class's instance.

class Ctl
  def method_missing(name, *args)
    return 7 if name == :length
    return :zorked if name == :zork
    return :head if name == :first
    super
  end
end

class Raiser
  def method_missing(name, *args)
    return 8 if name == :length
    raise NoMethodError, "no #{name} on Raiser"
  end
end

class Other
  def length = 9
end

class Polite
  def method_missing(name, *args)
    name == :size ? 11 : super
  end

  def respond_to_missing?(name, include_private = false)
    name == :size || super
  end
end

def len(to) = to.length
def ln2(to) = to.length
def ln3(to) = to.length
def ln4(to) = to.first
def zk(to) = to.zork
def sz(to) = to.size
def three(to) = to.length
def blk(to) = yield(to).length

p len("abc")
p len(Ctl.new)

p ln2([1, 2])
p ln2(Raiser.new)
p ln2("hello")

p ln3({a: 1})
p ln3(Ctl.new)
p ln3(:sym)

p ln4(1..4)
p ln4(Ctl.new)
begin
  ln4(5)
rescue NoMethodError => e
  p e.class
end
begin
  ln4(1.5)
rescue NoMethodError => e
  p e.class
end
begin
  ln4(nil)
rescue NoMethodError => e
  p e.class
end

p zk(Ctl.new)
begin
  zk("abc")
rescue NoMethodError => e
  p e.class
end

p three("abcd")
p three(Ctl.new)
p three(Other.new)

p blk(Ctl.new) { |x| x }
p blk("xy") { |x| x }

p sz(Polite.new)
p sz("abcde")
p Polite.new.respond_to?(:size)

begin
  Raiser.new.zork
rescue NoMethodError => e
  p e.message
end

class Bag < Array
  def method_missing(n, *a, &b)
    return (b ? b.call(5) : 4) if n == :zork
    super
  end
end
bag = Bag.new
p bag.zork { |x| x + 1 }
p bag.zork
p bag.length

class Blk
  def method_missing(n, *a, &b)
    return b.call(5) if n == :zork
    super
  end
end
def bz(to) = to.zork { |x| x * 2 }
p bz(Blk.new)
p((bz("s") rescue $!.class))

class Port
  def method_missing(n, *a)
    return p([:set, a]) if n == :port=
    super
  end
end
def st(to)
  x, to.port = 1, 2
  x
end
p st(Port.new)
p((st("s") rescue $!.class))

anon = Class.new do
  def method_missing(n, *a)
    return 12 if n == :length
    super
  end
end
def an(to) = to.length
p an("abc")
p an(anon.new)

solo = Object.new
def solo.method_missing(n, *a)
  return 13 if n == :length
  super
end
def so(to) = to.length
p so("abcd")
p so(solo)

def pick(i) = i == 0 ? Ctl.new : "abc"
p pick(0).length
p pick(1).length
[Ctl.new, "ab"].each { |x| p x.length }
h = {a: Ctl.new, b: "abcde"}
p h[:a].length
p h[:b].length
