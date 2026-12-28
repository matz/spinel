# `self.class.new` with arguments in a class with no initialize: CRuby's
# count check, after the arguments ran, on the call alone.
class Desk
  def direct(*args) = self.class.new(*args)
  def named(*args) = Desk.new(*args)
  def kw(**o) = self.class.new(**o)
  def both(*a, **o) = self.class.new(*a, **o)
  def two(x) = self.class.new(x, (puts "ran"; 2))
  def key(x) = self.class.new(k: x)
  def chosen(on, *args) = on ? self.class.new(*args) : :off
  def block(*args, &b) = self.class.new(*args, &b)
  def anon(*) = self.class.new(*)
  def fwd(...) = self.class.new(...)
  def own = 7
end

class Sender
  def self.fmt(x) = "f#{x}"
  def method_missing(name, *args)
    self.class.respond_to?(name) ? self.class.send(name, *args) : super
  end
  def respond_to_missing?(name, priv = false) = self.class.respond_to?(name) || super
end

class Oops < StandardError
  def again(*args) = self.class.new(*args)
end

class Filled
  def initialize(a, b = 2) = (@a = a; @b = b)
  def again(*args) = self.class.new(*args)
  def sum = @a + @b
end

def try
  r = yield
  puts(r.is_a?(Desk) ? r.own : r.inspect)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

d = Desk.new
try { d.direct }
try { d.direct(1) }
try { d.direct(1, 2) }
try { d.direct(*[]) }
try { d.named }
try { d.named(3) }
try { d.kw }
try { d.kw(a: 1) }
try { d.both }
try { d.both(1, a: 2) }
try { d.two(1) }
try { d.key(1) }
try { d.chosen(false, 1) }
try { d.chosen(true) }
try { d.chosen(true, 1) }
try { d.block { 1 } }
try { d.block(1) { 1 } }
try { d.anon }
try { d.anon(1, 2, 3) }
try { d.fwd }
try { d.fwd(4, 5) }

s = Sender.new
try { s.fmt(1) }
try { s.public_send("FMT".downcase, 2) }
try { s.public_send("NEW".downcase).class }
try { s.public_send("NEW".downcase, 1) }
try { Oops.new("a").again("b").message }
try { Oops.new("a").again.message }
try { Oops.new("a").again(1, 2) }
try { Filled.new(1).again(5).sum }
try { Filled.new(1).again(5, 6).sum }
try { Filled.new(1).again }
