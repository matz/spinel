# A define_method loop in a `class << self` of an instance method defines the
# methods of that object.
class A
  def mk
    class << self
      [:x, :y].each { |m| define_method("s_#{m}") { m } }
    end
    self
  end
end
p A.new.mk.s_x, A.new.mk.s_y
