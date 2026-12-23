require "strscan"
# a boxed copy of a subclass is the scanner's copy (no fixed_anchor), and clone's freeze: reaches the hook
class N < StringScanner; attr_accessor :x; end
s = N.new("a\nb", fixed_anchor: true); s.x = [1]; s.scan(/a/)
[s.dup, [s, 1][0].dup, [s, 1][0].clone].each { |y| p y.class, y.x, y.fixed_anchor?, y.pos, y.matched }
class F < StringScanner
  def initialize_clone(o, freeze: nil); $stdout.puts freeze.inspect; super(o, freeze: freeze); end
end
f = F.new("ab")
p f.clone(freeze: true).frozen?, f.clone(freeze: false).frozen?, f.clone.frozen?
