# Late top-level respond_to? must not gate boxed splat conversions before its def runs
def spread_boxed(obj)
  box = [obj, 1][0]
  [*box]
end

class TopRtTarget
  def method_missing(name, *args)
    name == :to_a ? [:mm_top_rt] : super
  end
end

k = TopRtTarget.new
p [:before_top_rt, spread_boxed(k)]

def respond_to?(name, include_all = false) = false

p [:after_top_rt, spread_boxed(k).map(&:class)]
