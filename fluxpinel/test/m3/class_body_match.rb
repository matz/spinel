# The body of a class has its own $~, which its define_method blocks share
def t(l) = puts("#{l}: #{yield.inspect}")
class C
  define_method(:m) { "xab" =~ /ab/; $~ && $~[0] }
  define_method(:m2) { |s| s.match(/a(b)/); $1 }
  define_method(:m3) { [1].each { "zq" =~ /q/ }; $~ && $~[0] }
  define_method(:m4) { $~ && $~[0] }
  define_method(:m5, &:to_s)
  define_method(:m6) { "a" =~ /a/; m4 }
  l = lambda { "lam" =~ /l/; $~[0] }
  define_method(:m7, &l)
end
t(1) { C.new.m }; p $~
t(2) { C.new.m2("ab") }; p $~, $1
t(3) { C.new.m3 }; p $~
"keep" =~ /ee/
t(4) { C.new.m4 }; p $~[0]
t(6) { C.new.m6 }; p $~[0]
t(7) { C.new.m7 }; p $~[0]
class D; "body" =~ /od/; X = $~[0]; end
p D::X, $~[0]
module E; "body" =~ /bo/; p $~[0]; end
p $~[0]
class << D; "sing" =~ /in/; p $~[0]; end
p $~[0]
o = Object.new
o.instance_eval { "ie" =~ /ie/ }
p $~[0]
C.class_eval { "ce" =~ /ce/ }
p $~[0]
o.define_singleton_method(:q) { "dsm" =~ /ds/; $~[0] }
p o.q, $~[0]
Class.new { "cn" =~ /cn/ }
p $~[0]
def dm = C.class_eval { "zz" =~ /zz/; $~[0] }
p dm, $~[0]
S = Struct.new(:a) { "st" =~ /st/; def r = "rr" =~ /rr/ }
p $~[0]
S.new(1).r
p $~[0]
class F; p $~; "ff" =~ /ff/; class G; p $~; "gg" =~ /gg/; end; p $~[0]; end
p $~[0]

# the superclass and the operand of a nested class run in the body around it
"keep" =~ /ee/
class Around
  class Inner < ("x" =~ /x/; Object); end
  p $~[0]
end
p $~[0]
class Around
  class << ("y" =~ /y/; self); end
  p $~[0]
end
p $~[0]
module Beside
  class (("z" =~ /z/; self))::Named; "w" =~ /w/; end
  module (("v" =~ /v/; self))::Mod; end
  p $~[0]
end
p $~[0]
class Around
  def (("u" =~ /u/; self)).made = 1
  p $~[0]
end
p $~[0]

# with no $~ read in the body, a receiver in a block, and a Regexp in a constant
R = /b/
def bodies
  "keep" =~ /ee/
  yield
  p $~[0]
end
bodies { class Quiet; class Inner < ("x" =~ /x/; Object); end; end }
bodies { class Quiet; class << ("x" =~ /x/; self); end; end }
"keep" =~ /ee/
class Quiet; class Inner; "x" =~ /x/; end; end
p $~[0]
class Quiet; 1.times { def (("x" =~ /x/) && Object.new).f = 1; }; end
p $~[0]
class Quiet; s = +"abc"; s[R] = "y"; p s; end
p $~[0]
class Quiet; p R === "abc"; case "abc" when R then p 1 end; end
p $~[0]
class Quiet; p ["abc"].any?(R), "abc".index(R), "abc".send(:=~, R); end
p $~[0]
module Quiet2; eval('"x" =~ /x/'); end
p $~[0]
module Quiet2; def self.b = binding; binding.eval('"x" =~ /x/'); end
p $~[0]
