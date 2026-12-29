# =~ and !~ on boxed values where a class of the program defines =~: a literal Regexp operand reaches
# it as any other does, a String or Symbol sets $~, and !~ is =~ negated.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Foo; def =~(o) = o.is_a?(Regexp) ? 5 : nil; end
class Baz; end
def m(v)
  if v =~ /(b)(c)?/
    [$~ && $~[0], $1, $2, $`]
  else
    [:no, $~]
  end
end
["abc", :zbz, nil, "q", Foo.new, "xb"].each { |v| t("m") { m(v) } }
def n(v) = (v !~ /b(.)/) ? :no : [$1, $~.to_s]
["abc", :zbz, nil, "q", "xb"].each { |v| t("n") { n(v) } }
[Baz.new, 3, [1], {}].each { |v| t("e") { v =~ /a/ } }
[Baz.new, 3, [1], {}].each { |v| t("e") { v !~ /a/ } }
t("c") { ["abc", "x", Foo.new].count { |v| v =~ /b/ } }
t("w") { ["abc", "x", Foo.new].select { |v| v !~ /b/ } }
t("r") { [/a/, "x"].map { |v| v =~ /b/ } }
i = 1
[Foo.new, "a1b"].each { |v| t("d") { v =~ /#{i}b/ } }
r = /b/
[Foo.new, "a1b"].each { |v| t("d") { v =~ r } }
[Foo.new, "a1b"].each { |v| t("d") { v !~ r } }
class Bar; def =~(o) = nil; end
[Foo.new, Bar.new, "ab", "zz", :ab, :zz, nil, /ab/].each { |v| t("n") { v !~ /a/ } }
[Baz.new, 1, 2.5, [1], {a: 1}].each { |v| t("m") { v !~ /a/ } }
[Foo.new, Bar.new, "ab", :zz].each { |v| t("s") { v !~ "x" } }
