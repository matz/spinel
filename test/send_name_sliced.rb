# A send whose name is cut out of a String or a Symbol (`n[2..]`, a match's
# `m[1]`, `$1`) reaches methods no literal of the program names.
class M
  def fwd(n) = __send__(n[2..])
  def method_missing(name, ...) = name.start_with?("x_") ? __send__(name[2..], ...) : super
  def respond_to_missing?(n, p = false) = n.start_with?("x_") || super
  def one = 1
  def add(a, b) = a + b
  def twice = yield(2)

  def len(n) = send(n[2, 3])
  def back(n) = public_send(n[0...-1])
  def re(n) = __send__(n[/[a-z]+$/])
  def cap(n) = __send__(n[/x_(.*)/, 1])
  def at(n, r) = __send__(n[r])
  def tail(n, *a, &b) = __send__(n[2..], *a, &b)
  def meth(n) = method(n[2..]).call
  def asks(n) = respond_to?(n[2..], true)

  def local(n)
    m = n[2..]
    __send__(m)
  end

  def hand(n) = take(n[2..])
  def take(m) = __send__(m)

  def match(n)
    m = n.match(/x_(?<rest>.*)/)
    [__send__(m[1]), __send__(m[:rest])]
  end

  def last_match(n)
    n =~ /x_(.*)/
    __send__($1)
  end
end
m = M.new
p m.fwd("x_one"), m.fwd(:x_one), m.x_one, m.x_add(1, 2)
p m.len("x_one"), m.back("one="), m.re("X_one"), m.cap("x_one"), m.at("x_one", 2..), m.at("x_one", /o.*/)
p m.tail("x_add", 3, 4), m.tail("x_twice") { |v| v * 5 }
p m.meth("x_one"), m.asks("x_one"), m.asks("x_none")
p m.local("x_one"), m.hand("x_one"), m.match("x_one"), m.last_match("x_one")

# a name no method has, and a private one
class P
  def go(n) = public_send(n[2..])
  def in(n) = send(n[2..])
  private def hid = :hid
end
%w[x_hid x_nope].each do |n|
  P.new.go(n)
rescue NoMethodError => e
  p e.message
end
p P.new.in("x_hid")

# a String subclass's slice
class Name < String; end
p m.fwd(Name.new("x_one"))
