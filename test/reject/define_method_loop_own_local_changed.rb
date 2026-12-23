# The block changes the String the name is made of: the name is not the literal
# written, so the loop is refused. (CRuby: "s_xz".)
class A
  [:x].each do |m|
    n = "s_#{m}"
    n << "z"
    define_method(n) { n }
  end
end
p A.new.s_xz
