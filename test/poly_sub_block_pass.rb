# sub, gsub, sub! and gsub! with a pattern and a `&b` on a value that is a
# String in one call and another kind in the next: the block takes the
# matched String.
def subst(o, name, pat, &b) = b ? o.__send__(name, pat, &b) : o.to_s
def one(o, pat, &b) = b ? o.sub(pat, &b) : o.to_s
def all(o, pat, &b) = b ? o.gsub(pat, &b) : o.to_s

p one(1, "q")
p one("abc", "b") { |m| m.upcase }
p all("banana", /an/) { |m| "<#{m}>" }
p all(:sym, "y")
s = +"hello"
p subst(s, :sub!, "l") { "L" }, s
t = +"hello"
p subst(t, :gsub!, "l") { |m| m * 2 }, t
p subst(+"abc", :gsub!, "z") { "?" }

class Wrapper
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = b ? @o.__send__(m, *a, &b) : @o.__send__(m, *a)
  def respond_to_missing?(m, include_private) = @o.respond_to?(m, include_private)
end

Wrapper.new(1)
p Wrapper.new("abc").upcase
p Wrapper.new("abc").sub("a") { "z" }
p Wrapper.new("a-b-c").gsub("-") { |m| m + m }
