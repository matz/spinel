# `def self.m` inside an instance method defines a method on the one
# instance that runs it (#11157).
class Box
  def initialize(v)
    @v = v
  end

  def stub
    def self.with
      yield @v
    end
  end
end
b = Box.new(3)
b.stub
b.with { |x| p x }
p Box.new(4).respond_to?(:with)
