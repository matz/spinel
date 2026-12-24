module Mix; def mixed = :mixed; end
class W; include Mix; end
class E2; include Enumerable; def each; yield 5; end; end
[E2.new, W.new].each do |o|
  n = "include?"
  p((o.send(n, 5) rescue :nm))
end
