# A send of one of Kernel's functions to nil, an Integer, a String or another builtin value runs Kernel's function
# where the receiver's class has no method of the name (by CRuby's tables and the program's own methods), the
# receiver running first, once. A class with a method of the name (Array's program format, IO's print, Random's rand)
# keeps it, and a public_send or an explicit call stays closed.
def t(l)
  v = yield
  $stdout.puts("#{l} #{v.inspect}")
rescue StandardError => e
  $stdout.puts("#{l} #{e.class} #{e.message}")
end
class Integer
  def zap(*) = :izap
end
class Array
  def format(*) = :afmt
end
def top_only(*) = :top
def str_or_nil(i) = i.odd? ? +"ns" : nil
s = +"str"
a = [1, 2]
h = {k: 1}
f = 2.5
sy = :sym
r = 1..3
t("int fmt") { 5.send(:format, "%03d", 1) }
t("int spr") { 7.__send__(:sprintf, "%x", 255) }
t("str fmt") { s.send(:format, "%s-%s", 1, 2) }
t("str int") { s.send(:Integer, "12") }
t("str float") { s.send(:Float, "1.5") }
t("str rand") { s.send(:rand, 1) }
t("arr own") { a.send(:format, "%d", 1) }
t("arr p") { a.send(:p, 3) }
t("arr puts") { a.send(:puts, "ap") }
t("hash print") { h.send(:print, "hp\n") }
t("hash fmt") { h.send(:format, "%d", 4) }
t("flt rand") { f.send(:rand, 3..3) }
t("sym spr") { sy.send(:sprintf, "%d", 6) }
t("rng fmt") { r.send(:format, "%d", 7) }
t("nil fmt") { nil.send(:format, "%d", 8) }
t("nil puts") { nil.send(:puts, "np") }
t("true fmt") { true.send(:format, "%d", 9) }
t("false spr") { false.send(:sprintf, "%d", 10) }
t("bool") { (s.empty? ? false : true).send(:format, "%d", 11) }
t("int raise") { 1.send(:raise, ArgumentError, "boom") }
t("int putc") { 1.send(:putc, 65); $stdout.puts }
t("int printf") { 2.send(:printf, "%d\n", 12) }
t("int sleep") { 3.send(:sleep, 0) }
t("int top") { 4.send(:top_only) }
t("int zap") { 4.send(:zap, 1) }
[1, 2].each do |i|
  ns = str_or_nil(i)
  t("#{i} ns fmt") { ns.send(:format, "%d", 13) }
  t("#{i} ns rand") { ns.send(:rand, 1) }
end
t("ps fmt") { 5.public_send(:format, "%d", 1) }
t("expl fmt") { 5.format("%d", 1) }
t("recv once") { (print "E"; 5).send(:format, "%d", 15) }
t("arg once") { s.send(:format, "%d", (print "A"; 16)) }
t("two") { [5.send(:format, "%d", 1), s.send(:format, "%d", 2)] }
t("stmt") { 5.send(:print, "S"); s.send(:print, "T\n"); 1 }
t("io own") { $stdout.send(:print, "io\n") }
t("rnd own") { Random.new(1).send(:rand, 1) }
t("str sub") { s.send(:format, "%d", 17).sub("1", "x") }
t("int val") { x = 5.send(:Integer, "18"); x + 1 }
