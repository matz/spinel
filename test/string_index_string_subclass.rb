# an instance of a String subclass is text to look for in s[x], slice and slice!, not a position
class Name < String; end
class Nick < Name; end
class Loud < String
  def to_s = "zz"
  def to_str = "zz"
end
class Like
  def to_str = "el"
end

s = Name.new("el")
h = +"hello"
p h[s], h.slice(s), h&.[](s), h[Nick.new("lo")], h[Name.new("zz")], h[Loud.new("el")]
p h[s].class
p h.slice!(s), h
p h.slice!(Name.new("zz")), h

n = Name.new("hello")
p n[s], n[n], n.slice!(s), n

def pick(f) = f ? Name.new("he") : nil
p "hello"[pick(true)]
[-> { "hello"[pick(false)] }, -> { "hello"[Like.new] }].each do |l|
  l.call
rescue TypeError => e
  puts e.message
end
