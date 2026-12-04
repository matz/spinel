# A class method calling a class method only a subclass defines, written or
# computed: self is the subclass the call went to, which answers; on the base
# class itself the call raises NoMethodError, as in CRuby.
class Tok
  def self.pick = from_c(1)
  def self.pick_self = self.from_c(2)
  def self.pick_by(n) = send(n, 3)
  def self.pick_method(n) = method(n).call(4)
  def self.from_a(x) = "a#{x}"
end

class SubTok < Tok
  def self.from_c(x) = "c#{x}"
end

class OtherTok < Tok
  def self.from_c(x) = "o#{x}"
end

p SubTok.pick, OtherTok.pick
p SubTok.pick_self
p SubTok.pick_by([:from_c, :from_a][ARGV.size]), Tok.pick_by(:from_a)
p OtherTok.pick_method([:from_c, :from_a][ARGV.size])
begin
  Tok.pick
rescue NoMethodError => e
  p e.class
end
