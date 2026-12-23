# The block writes a local of the class body, which the runs share. (CRuby prints
# "s_y" each time.)
class A
  n = "outer"
  [:x, :y].each do |m|
    n = "s_#{m}"
    define_method(n) { n }
  end
  p n
end
p A.new.s_x, A.new.s_y
