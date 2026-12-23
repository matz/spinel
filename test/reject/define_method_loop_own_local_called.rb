# A value the block writes after a define_method runs the method, which
# changes the String the next name is made of: refused. (CRuby:
# [:s_x, :s_xz_q].)
class A
  [:x].each do |m|
    n = "s_#{m}"
    define_method(n) { n << "z" }
    w = new.s_x
    define_method("#{n}_q") { w }
  end
end
p A.instance_methods(false).sort
