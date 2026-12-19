# String#upto on the String a typed find answers, in the shapes that keep
# the call (a flag or limit known only at run time, safe navigation, no
# block) and the one the Range walk takes. A boxed block parameter takes
# each member's String; `&.` on a find that found nothing answers nil.
def first_with(a, i) = a.find { |s| s.start_with?(i) }

def walk(from, to)
  r = from.upto(to) { |x| print x, " " }
  puts
  r
end

def flagged(from, to, excl)
  from.upto(to, excl) do |x|
    x = x.size if x.end_with?("c")
    print x, " "
  end
  puts
end

def safe(from, to)
  r = from&.upto(to) { |x| print x, " " }
  puts
  r
end

def lazy(from, to) = from.upto(to)

p walk(first_with(["ab", "cd"], "a"), "ad")
flagged(first_with(["ab"], "a"), "ad", ARGV.empty?)
flagged(first_with(["ab"], "a"), "ad", !ARGV.empty?)
p safe(first_with(["ab", "cd"], "a"), "ad")
p safe(first_with(["ab", "cd"], "z"), "ad")
e = lazy(first_with(["ab"], "a"), "ad")
p e.class, e.to_a
h = ARGV.empty? ? nil : "ab"
p(h&.upto("ad") { |x| p x })
