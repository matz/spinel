# a module included, or prepended, after Enumerable's method has been called,
# whose method of the name hands its `...` on by super
class Many
  include Enumerable
  def each(&block)
    [1, 2].each(&block)
    self
  end
end

def show
  r = yield
  p r.is_a?(Many) ? :self : r
end

m = Many.new
2.times do |i|
  if i == 1
    class Many
      module Late
        def sum(...) = super
        def to_a(...) = super
        def all?(...) = super
        def each_entry(...) = super
        def min_by(...) = super
      end
      include Late
      module Ahead
        def entries(...) = super
        def none?(...) = super
        def reverse_each(...) = super
        def to_h(...) = super
        def max_by(...) = [:ahead, super]
      end
      prepend Ahead
    end
  end
  show { m.sum { |x| x * 2 } }
  show { m.to_a }
  show { m.all? { |x| x > 1 } }
  show { m.each_entry { |x| p x } }
  show { m.min_by { |x| -x } }
  show { m.entries }
  show { m.none? { |x| x > 1 } }
  show { m.reverse_each { |x| p x } }
  show { m.to_h { |x| [x, 1] } }
  show { m.max_by { |x| -x } }
end
