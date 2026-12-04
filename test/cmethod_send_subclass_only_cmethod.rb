# A class method sending, by a name the run computes, to a class method
# only a subclass defines: CRuby runs it when self is that subclass, and
# raises NoMethodError naming the class for a class that lacks it.
class Tok
  def self.choose(n) = send(n, 1)
  def self.choose_m(n) = method(n).call(2)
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

names = [:from_c, :from_a]
p SubTok.choose(names[ARGV.size])
p SubTok.choose(names[ARGV.size + 1])
p OtherTok.choose(names[ARGV.size])
p SubSub.choose(names[ARGV.size])
p Tok.choose(names[ARGV.size + 1])
[Tok, Plain].each do |k|
  p k.choose(names[ARGV.size])
rescue NoMethodError => e
  p e.class
  p e.message
end
p SubTok.choose_m(names[ARGV.size])
p Tok.choose_m(names[ARGV.size + 1])
