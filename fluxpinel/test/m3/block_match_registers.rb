# A block that can touch $~ runs in the registers of its home, and one that cannot leaves them
def own = ("zz" =~ /z/; yield; $~[0])
def far(re, s)
  own { s =~ re }
  $~ && $~[0]
end
def idx(re, s) = (own { s[re] }; $~ && $~[0])
def eqq(re, s) = (own { re === s }; $~ && $~[0])
def kase(re, s) = (own { case s when re then 1 end }; $~ && $~[0])
def patt(re, s) = (own { case s; in ^re then 1; end }; $~ && $~[0])
def sent(re, s) = (own { s.send(:match, re) }; $~ && $~[0])
def named(re, s) = (own { s.public_send("hctam".reverse, re) }; $~ && $~[0])
def deep(re, s) = (own { own { [1].each { s =~ re } } }; $~ && $~[0])
def lam(re, s) = (l = -> { s =~ re }; own { l.call }; $~ && $~[0])
def ev(re, s) = (own { eval("s =~ re") }; $~ && $~[0])
def bind(re, s) = (own { binding.eval("s =~ re") }; $~ && $~[0])
def quiet(re, s) = (s =~ re; own { 1 + 1 }; $~ && $~[0])
def reads(re, s) = (s =~ re; r = nil; own { r = $~[0] }; r)
def nth(re, s) = (s =~ re; r = nil; own { r = $1 }; r)
def any(re, s) = (own { [s].any?(re) }; $~ && $~[0])
def splt(re, s) = (own { s.gsub(re) { $&.upcase } }; $~ && $~[0])
%i[far idx eqq kase patt sent named deep lam ev bind quiet reads nth any splt].each { |m| p [m, send(m, /(b)/, "abc")] }
class Body
  "body" =~ /o/
  define_method(:plain) { |x| x + 1 }
  define_method(:look) { $~ && $~[0] }
  define_method(:find) { |s| s =~ /b/; $~[0] }
  L = -> { $~ && $~[0] }
  Q = ->(x) { x * 2 }
end
b = Body.new
"top" =~ /t/
p b.plain(1), $~[0], b.look, b.find("abc"), b.look, $~[0], Body::L.call, Body::Q.call(2), $~[0]
alias $last_match $~
def ali = (own { $last_match = nil }; $~)
p ali
# forms that match without the name of a match or a Regexp literal in the block
RE = /b(\d)/
def y = ("zz9" =~ /z(\d)/; yield)
def after
  "a7" =~ /a(\d)/
  yield
  p $~ && $~[0]
end
S = "ab2c"
after { y { [S, RE].inject(:=~) } }
def f0(s, re) = ("a7" =~ /a(\d)/; y { s in ^re }; p($~ && $~[0]))
f0(+"ab2c", RE)
def f1(s, re) = ("a7" =~ /a(\d)/; y { s => ^re }; p($~ && $~[0]))
f1(+"ab2c", RE)
def f2(s, re) = ("a7" =~ /a(\d)/; y { s in RE }; p($~ && $~[0]))
f2(+"ab2c", RE)
def f3(s, re) = ("a7" =~ /a(\d)/; y { s[re] ||= "y" }; p($~ && $~[0]))
f3(+"ab2c", RE)
def f4(s, re) = ("a7" =~ /a(\d)/; y { s[re] &&= "y" }; p($~ && $~[0]))
f4(+"ab2c", RE)
def f5(s, re) = ("a7" =~ /a(\d)/; y { s[re] += "y" }; p($~ && $~[0]))
f5(+"ab2c", RE)
def f6(s, re) = ("a7" =~ /a(\d)/; y { s[re], k = "y", 1 }; p($~ && $~[0]))
f6(+"ab2c", RE)
def f7(s, re) = ("a7" =~ /a(\d)/; y { [s, re].reduce(:match) }; p($~ && $~[0]))
f7(+"ab2c", RE)
def f8(s, re) = ("a7" =~ /a(\d)/; y { [s, re].reduce(:[]) }; p($~ && $~[0]))
f8(+"ab2c", RE)
def f9(s, re) = ("a7" =~ /a(\d)/; y { [s].each { |x| [x].each { |z| z.slice(re) } } }; p($~ && $~[0]))
f9(+"ab2c", RE)
def f10(s, re) = ("a7" =~ /a(\d)/; y { s !~ re }; p($~ && $~[0]))
f10(+"ab2c", RE)
def f11(s, re) = ("a7" =~ /a(\d)/; y { s.index(re) }; p($~ && $~[0]))
f11(+"ab2c", RE)
def f12(s, re) = ("a7" =~ /a(\d)/; y { case s when re then 1 end }; p($~ && $~[0]))
f12(+"ab2c", RE)
def f13(s, re) = ("a7" =~ /a(\d)/; y { begin; raise s; rescue => e; e.message[re]; end }; p($~ && $~[0]))
f13(+"ab2c", RE)
def f14(s, re) = ("a7" =~ /a(\d)/; y { x = s; x = x.sub(re, x) }; p($~ && $~[0]))
f14(+"ab2c", RE)
def f15(s, re) = ("a7" =~ /a(\d)/; y { 1 + 1 }; p($~ && $~[0]))
f15(+"ab2c", RE)
def f16(s, re) = ("a7" =~ /a(\d)/; y { z = 1; z += 2; [z].size }; p($~ && $~[0]))
f16(+"ab2c", RE)
def f17(s, re) = ("a7" =~ /a(\d)/; y { k = s.start_with?(re) }; p($~ && $~[0]))
f17(+"ab2c", RE)
def f18(s, re) = ("a7" =~ /a(\d)/; y { m = re.method(:match); m.call(s) }; p($~ && $~[0]))
f18(+"ab2c", RE)
def f19(s, re) = ("a7" =~ /a(\d)/; y { z = s if s =~ re }; p($~ && $~[0]))
f19(+"ab2c", RE)
def f20(s, re) = ("a7" =~ /a(\d)/; y { "#{s[re]}" }; p($~ && $~[0]))
f20(+"ab2c", RE)
def f21(s, re) = ("a7" =~ /a(\d)/; y { s.then { |q| q.partition(re) } }; p($~ && $~[0]))
f21(+"ab2c", RE)
