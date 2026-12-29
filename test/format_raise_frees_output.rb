# A format whose argument's conversion raises, after more output than fits
# the stack, leaves none of it behind.
class NoInt
  def to_int = raise(IOError, "no int")
end
class NoStr
  def to_s = raise(IOError, "no str")
end
def rss = `ps -o rss= -p #{Process.pid}`.to_i / 1024
LONG = "x" * 300_000
def fail_many(fmt, args)
  msg = nil
  1_000.times do
    fmt % args
  rescue StandardError => e
    msg = "#{e.class}: #{e.message}"
  end
  msg
end
def t(name, fmt, args)
  before = rss
  msg = fail_many(fmt, args)
  grown = rss - before
  puts "#{name}: #{msg}, #{grown < 150 ? "steady" : "grew by #{grown} MB"}"
end
fail_many(LONG + "%d %d", [1])   # (the heap at its working size)
t("nil width", LONG + "%*d", [nil, 1])
t("to_int", LONG + "%d", [NoInt.new])
t("width to_int", LONG + "%*d", [NoInt.new, 1])
t("to_s", LONG + "%s", [NoStr.new])
t("char", LONG + "%c", [NoInt.new])
t("strict", LONG + "%d", ["abc"])
t("float", LONG + "%f", ["abc"])
t("few", LONG + "%d %d", [1])
t("key", LONG + "%<a>d", [{ b: 1 }])
s = format("%s|%s|%-700d|%s", "a" * 600, "é" * 2000, 5, "z" * 5000)
p s.size, s.bytesize, s[598, 6], s[-5001, 3]
p format("%s" * 200, *(1..200).map { |i| i.to_s * 9 }).sum
p format("%600s%s", "a", "\xff".b).encoding, format("%s\0%600d", "b", 7).bytesize
# a long result is a String like any other: it grows, changes and is a key
s = format("%s-%d", "k" * 700, 5)
t = format("%s-%d", "k" * 700, 5)
h = { s => 1 }
p s == t, h[t], s.hash == t.hash, s.size, s[-3, 3]
s = +s
s << "é" << "x" * 400
p s.size, s.bytesize, s[700, 5], s.reverse[-2, 2], t.size, (t + "!").size, t.sub("-5", "+").size
