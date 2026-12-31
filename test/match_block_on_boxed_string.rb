# match with a block argument on a receiver only the run tells: a String, a
# Symbol, or an object of a class with a match of its own.
class Own
  def match(x, *r) = [:own, x, *r, block_given? ? yield(1) : nil]
end
def match(s, pat, &b) = s.match(pat, &b)
twice = proc { |m| m[0] * 2 }
any = proc { |m| m.is_a?(Integer) ? m : m[0] }
none = nil

s = ["a1b2", 1][0]
p s.match(/a/, &twice)
p s.match(/a/, 0, &twice)
p s.match(/\d/, 2, &twice)
p s.match(/z/, &twice)
p s.match(/a/, &none)
p match(s, /(.)1/) { |m| m[1] }
p match(s, /(.)1/)
p match("a1b2", /b/)
p [Own.new, "a1"].map { |e| e.match(/a/, &any) }.map(&:class)
p [Own.new, "a1", :xa].map { |e| match(e, /a/) }.map(&:class)
p [:sym, "x"].map { |e| e.match(/[xy]/, &twice) }
