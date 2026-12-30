# `x.include?("s" => 2)` on an Array or a Hash beside a class whose include? takes keywords: the Hash held for the call
# is compared as the kind it is
class Own
  def include?(*a, **k) = [:include?, a, k]
end
def f(x) = x.include?("s" => 2)
def g(x) = x.include?({ "s" => 2 })
[Own.new, [{ "s" => 2 }], [{ "s" => 2 }, { k: 1 }], { { "s" => 2 } => 1 }].each { |x| p f(x), g(x) }
