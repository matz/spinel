# spinel: rbs-seed-run
# A parameter an --rbs signature declares Integer takes a Bignum the program
# passes: in RBS a Bignum is an Integer. Pinned to the 64-bit slot, the call
# raised "wrong argument type Integer (expected Integer)". A positional, a
# nilable one, a default, a keyword and its default, each also handed a
# small Integer by another call.

module IpsbCalc
  def self.big?(a) = a > 2**63
  def self.ident(a) = a
  def self.pair(a, b) = [a == b, a < b]
  def self.maybe(a) = a.nil? ? :none : a + 1
  def self.twice(a = 2**65) = a * 2
  def self.kw(x:, y: 2**66) = x - y
  def self.info(n) = [n.class, n.to_s, n.bit_length]
end

class IpsbAcc
  def initialize
    @sum = 0
  end

  def add(n)
    @sum += n
    self
  end

  def sum = @sum
end

p IpsbCalc.big?(2**70), IpsbCalc.big?(5)
p IpsbCalc.ident(2**70), IpsbCalc.ident(7)
p IpsbCalc.pair(2**70, [3r, "s"].first)
p IpsbCalc.maybe(nil), IpsbCalc.maybe(2**64), IpsbCalc.maybe(3)
p IpsbCalc.twice, IpsbCalc.twice(4)
p IpsbCalc.kw(x: 2**80), IpsbCalc.kw(x: 10, y: 3)
p IpsbCalc.info(2**100), IpsbCalc.info(2)
p IpsbAcc.new.add(2**64).add(1).sum
