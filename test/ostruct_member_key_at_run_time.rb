# A member named like a method an OpenStruct answers, by a name only the
# run knows (a local, a method, a computed Symbol), answers ahead of the
# method, as CRuby's does; a boxed OpenStruct takes any writer; and
# respond_to? answers for its members, their writers and its methods.
require "ostruct"
k = :to_h
o4 = OpenStruct.new(k => 9)
p o4.to_h
o5 = OpenStruct.new
o5[k] = 8
p o5.to_h
def nm = "class"
o6 = OpenStruct.new(nm => 3)
p o6.class
h = { "inspect" => 1 }
o7 = OpenStruct.new(h)
p o7.inspect
o8 = OpenStruct.new(a: 1)
p o8.to_h, o8.class, o8.inspect
names = %i[hash then]
o9 = OpenStruct.new(names.to_h { |n| [n, n.to_s] })
p o9.hash, o9.then
n2 = ("to_" + "s").to_sym
o10 = OpenStruct.new(n2 => "member")
p o10.to_s
o11 = OpenStruct.new
o11[("cla" + "ss").to_sym] = 4
p o11.class
o13 = OpenStruct.new(a: 1)
p o13.class, o13.to_s
ro = OpenStruct.new(a: 1)
p ro.respond_to?(:class), ro.respond_to?(:a), ro.respond_to?(:b), ro.respond_to?(:to_h), ro.respond_to?(:a=), ro.respond_to?("a"), ro.respond_to?(:dig), ro.respond_to?(:class!), ro.respond_to?(:b=), ro.respond_to?(:each_pair)
rb = [OpenStruct.new(a: 1), 1].first
p rb.respond_to?(:class), rb.respond_to?(:a), rb.respond_to?(:b), rb.respond_to?(:to_h), rb.respond_to?(:a=), rb.respond_to?("a"), rb.respond_to?(:dig), rb.respond_to?(:class!), rb.respond_to?(:b=), rb.respond_to?(:each_pair)
bx = [OpenStruct.new(a: 1), 1].first
bx.c = 2
p bx.c, bx.to_h, bx.a
bx.freeze
p bx.frozen?
cx = [OpenStruct.new(a: 1), 1].first
p cx.to_h, cx.a
cx[:b] = 3
p cx.b, cx.respond_to?(:a)
cy = [OpenStruct.new(a: 1), 1].first
cy.zz = 1
p cy.zz
