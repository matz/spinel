# Enumerator::Chain, Product and ArithmeticSequence, whose instances share one
# type with every Enumerator: ===, `in`, `when` and is_a? agree, by the class's
# name, an alias of it and a path to an alias. `in` with an alias of File too.
Ch = Enumerator::Chain
Pr = Enumerator::Product
Fl = File
St = File::Stat
module W
  Ch = Enumerator::Chain
  As = Enumerator::ArithmeticSequence
  Fl = File
  Io = IO
  St = File::Stat
end

c = [1].each + [2]
r = Enumerator.product([1], [2])
e = [1].each
a = 1.step(5, 2)
p [Enumerator::Chain === c, Enumerator::Chain === r, Enumerator::Chain === e]
p [Enumerator::Product === c, Enumerator::Product === r, Enumerator::Product === e]
p [Enumerator::ArithmeticSequence === a, Enumerator::ArithmeticSequence === e]
p [Enumerator === c, Enumerator === e, Enumerable === c, Enumerator::Lazy === c]
p [Ch === c, Ch === e, Pr === r, Pr === c, W::Ch === c, W::Ch === e, W::As === a, W::As === e]
p [(c in Enumerator::Chain), (e in Enumerator::Chain), (r in Enumerator::Product), (a in Enumerator::ArithmeticSequence)]
p [(c in Ch), (e in Ch), (c in W::Ch), (e in W::Ch), (a in W::As), (c in Enumerator), (c in W::As)]
p [(case c when W::Ch then 1 else 2 end), (case e when Ch then 1 else 2 end)]
p [c.is_a?(Ch), c.is_a?(W::Ch), e.is_a?(W::Ch), a.is_a?(W::As)]
case r
in Enumerator::Chain then p :chain
in Enumerator::Product => x then p x.size
end
case e
in Enumerator::Chain | Enumerator::Product then p :sub
in Enumerator then p :plain
end
p(({ k: c } in { k: Enumerator::Chain }), ([c, e] in [Enumerator::Chain, Enumerator::Chain]))
n = ARGV.empty? ? nil : [1].each + [2]
p [(n in Enumerator::Chain), Enumerator::Chain === n, n.is_a?(Enumerator::Chain)]

f = File.open("/")
s = File::Stat.new("/")
p [(f in File), (f in Fl), (f in W::Fl), ($stdout in W::Fl), (f in W::Io), (s in St), (s in W::St), (f in W::St)]
f.close
g = ARGV.empty? ? nil : File.open("/")
p (g in W::Fl)
v = [e, c, a, 1][ARGV.size]
p [W::As === v, W::Ch === v, Enumerator === v, (v in W::Ch)]
