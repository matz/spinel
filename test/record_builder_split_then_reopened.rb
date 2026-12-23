# A constant written with Struct.new or Data.define on a value that may be
# the builtin, then reopened by a class header of its name: the header
# reopens the record class the write made, as it does for a plain write
S = (emi_w0 = Struct; emi_w0 = nil if ARGV.size > 99; emi_w0).new(:a)
x = S.new(1)
class S
  def _new_members = 42
  def self._new_members = 43
end
p [x.a, [S, nil][0].new(1).a, x._new_members, S._new_members]

P = (w = Struct; w = nil if ARGV.size > 99; w).new(:a, :b)
y = P.new(1, 2)
class P
  def sum = a + b
  def self.make = new(3, 4)
end
p y, y.sum, P.make.sum, P.members, P.name, y.class == P, y == P.new(1, 2)
p y.to_a, P.make.to_h

D = (v = Data; v = nil if ARGV.size > 99; v).define(:q)
class D
  def twice = q * 2
end
p D.new(q: 5).twice
