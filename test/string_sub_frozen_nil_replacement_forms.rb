# gsub! raises for the freeze before a nil replacement read any way; sub! converts first
class H
  attr_reader :a
  def initialize(r = nil) = (@r = r; @a = r)
  def go = @r
  def own
    s = "banana".freeze
    [-> { s.gsub!(/a/, @r) }, -> { s.gsub!("a", @r) }, -> { s.sub!(/a/, @r) }, -> { s.sub!("a", @r) }].each { |f| f.call rescue p $!.class }
  end
end
K = [nil, "x"][ARGV.size]
def get(x) = x
def run(&)
  h = H.new
  H.new("q")
  s = "banana".freeze
  l = get(nil); get("x")
  p((s.gsub!(/a/, h.go) rescue $!.class))
  s.gsub!(/a/, h.go) rescue p $!.class
  s.gsub!("a", h.go) rescue p $!.class
  s.gsub!(/a/, h.a) rescue p $!.class
  s.gsub!("a", h.a) rescue p $!.class
  s.gsub!(/a/, l) rescue p $!.class
  s.gsub!("a", K) rescue p $!.class
  s.gsub!(/a/, K) rescue p $!.class
  s.gsub!(/a/, [nil, 1][ARGV.size]) rescue p $!.class
  s.sub!(/a/, h.go) rescue p $!.class
  s.sub!("a", h.go) rescue p $!.class
  s.sub!(/a/, K) rescue p $!.class
  [1].each { |_; m| m = h.go; s.gsub!(/a/, m) rescue p $!.class }
  p((s.gsub!("a", h.go) rescue $!.class))
  p((s.sub!(/a/, h.go) rescue $!.class))
  t = +"banana"
  t.gsub!(/a/, h.go) rescue p $!.class
  p((t.sub!("a", h.go) rescue $!.class), t)
  h.own
end
H.new("z")
run
def v(x) = (puts "rep"; x)
k = v(nil); v("x")
s = "banana".freeze
p((s.gsub!(/a/, v(nil)) rescue $!.class))
p((s.gsub!("a", v(k)) rescue $!.class))
p((s.sub!(/a/, v(nil)) rescue $!.class))
p((s.gsub!(v("a"), "y") rescue $!.class))
t = +"banana"
p((t.gsub!(/a/, v("o")) rescue $!.class), t)
p((s.gsub!(/a/, (s = +"aaa"; nil)) rescue $!.class))
