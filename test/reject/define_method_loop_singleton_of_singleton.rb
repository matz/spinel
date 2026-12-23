# A define_method loop in a `class << self` inside another defines methods of
# the singleton class's own: refused. (CRuby: "s_x".)
class A
  class << self
    class << self
      [:x, :y].each do |m|
        n = "s_#{m}"
        define_method(n) { n }
      end
    end
  end
end
p A.singleton_class.s_x
