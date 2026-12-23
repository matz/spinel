# A define_method loop in a `class << self` body defines class methods.

module ModOne
  module S
    class << self
      [:x, :y].each do |m|
        n = "s_#{m}"
        define_method(n) { dep(n) }
        define_method("#{n}=") { |_| dep("#{n}=") }
      end
      private
        def dep(s) = "dep #{s}"
    end
  end
end
p ModOne::S.s_x, ModOne::S.s_y, ModOne::S.send(:s_x=, 1), ModOne::S.respond_to?(:s_y=), ModOne::S.respond_to?(:dep)

class Two
  class << self
    [:x, :y].each do |m|
      define_method("s_#{m}") { m }
    end
    %w[p q].each { |m| define_method("t_#{m}") { |a, b = 2| [m, a, b, name] } }
  end
end
class TwoSub < Two; end
p Two.s_x, TwoSub.s_y, Two.t_p(1), TwoSub.t_q(1, 3), Two.new.respond_to?(:s_x)

class Three
  L = %w[x y].freeze
  L.each_with_index do |m, i|
    k = "#{m}#{i}"
    define_method("s_#{k}?") { [k, i] }
  end
  class << self
    L.each { |m| define_method("t_#{m}") { m } }
  end
end
p Three.new.s_x0?, Three.new.s_y1?, Three.t_x, Three.t_y

class Four
  class << self
    private
    [:x, :y].each do |m|
      n = "s_#{m}"
      define_method(n) { n }
    end
    public
    def go = [s_x, s_y]
  end
end
p Four.go
begin; Four.s_x; rescue NoMethodError => e; puts e.message; end

class Five
  class << self
    [1, 2].each do |i|
      n = "v#{i}"
      define_method(n) { |&b| b ? b.call(n, i) : i }
    end
  end
end
p Five.v1, Five.v2 { |n, i| [n, i] }

class Six
  class << self
    [:x, :y].each do |m|
      n = "s_#{m}"
      define_method(n) { n }
    end
    def s_x = "later"
  end
  def s_y = "inst"
end
p Six.s_x, Six.s_y, Six.new.s_y

module HSeven
  class << self
    [:x, :y].each do |m|
      n = "s_#{m}"
      define_method(n) { |a = n, *r, &b| [a, r, b&.call(n)] }
    end
  end
  [:x, :y].each do |m|
    n = "i_#{m}"
    define_method(n) { |a = n| a.to_s + n }
  end
end
class U; include HSeven; end
p HSeven.s_x, HSeven.s_y(1, 2) { |v| v.upcase }, U.new.i_x, U.new.i_y(:q)
p HSeven.singleton_methods.sort, HSeven.method(:s_x).arity

class Eight
  class << self
    [:x, :y].each do |m|
      n = "s_#{m}"
      define_method(n) { |k: n| k }
    end
    [:v].each { |m| define_method(m) { |k: 1| [m, k] } }
  end
end
p Eight.s_x, Eight.s_y(k: 1), Eight.v, Eight.v(k: 2)

class Nine
  class << self
    def each_thing = [:x]
    [:x].each do |m|
      n = "s_#{m}"
      define_method(n) { self.name + n }
      define_method("#{n}!") { send(n) }
    end
  end
end
class NineSub < Nine
  class << self
    [:x].each do |m|
      n = "s_#{m}"
      define_method(n) { super() + "+" }
    end
  end
end
p Nine.s_x, NineSub.s_x, NineSub.s_x!
