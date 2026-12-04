# A class method calling, by its written name, a class method only a
# subclass defines: CRuby runs it when self is that subclass, and raises
# NoMethodError naming the class for a class that lacks it.
class Tok
  def self.pick = from_c(1)
  def self.pick_self(n) = self.from_c(n) + "!"
  def self.from_a(x) = "a#{x}"
end

class SubTok < Tok
  def self.from_c(x) = "c#{x}"
end

class OtherTok < Tok
  def self.from_c(x) = "o#{x}"
end

class SubSub < SubTok
end

class Plain < Tok
end

p SubTok.pick
p OtherTok.pick
p SubTok.pick_self(3)
p OtherTok.pick_self(4)
begin
  p Tok.pick
rescue NoMethodError => e
  p e.class
  p e.message
end
begin
  p Tok.pick_self(5)
rescue NoMethodError => e
  p e.message
end
p SubSub.pick
k = [SubSub, Plain][ARGV.size]
p k.pick_self(6)
begin
  p Plain.pick_self(7)
rescue NoMethodError => e
  p e.message
end
