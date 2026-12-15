# A String subclass instance is a String where a String argument is wanted:
# the String it carries is concatenated, looked up, compared and searched for.
class Name < String; end
a = Name.new("left-")
b = Name.new("Right")
p((b.prepend(a) rescue $!))
p((a.concat(b) rescue $!))
p "x".dup.concat(a, b), "x".dup.prepend(b)
h = {"left-" => 1}
k = Name.new("left-")
p h[k], h.key?(k), h.include?(k), h.fetch(k), h.dig(k)
h.delete(k)
p h
hs = {"bc" => "v"}
p hs[Name.new("bc")], hs.fetch(Name.new("zz"), "d")
p "abc".casecmp(Name.new("ABC")), "abc".casecmp?(Name.new("ABC"))
p "abd".casecmp(Name.new("ABC")), "abd".casecmp?(Name.new("ABC"))
n = Name.new("bc")
arr = ["bc", "x", "bc"]
p arr.include?(n), arr.index(n), arr.rindex(n), arr.count(n)
p [1].map { Name.new("p").concat(n) }
