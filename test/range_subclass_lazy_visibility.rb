# lazy on a Range subclass that undefines it, or changes what may call it or each
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
class NoLazy < Range
  undef_method :lazy
end
class BelowNoLazy < NoLazy; end
try { NoLazy.new(1, 3).lazy.to_a }
try { BelowNoLazy.new(1, 3).lazy.to_a }
class HiddenEach < Range
  private :each
end
try { HiddenEach.new(1, 3).lazy.map { |x| x * 2 }.to_a }
class HiddenLazy < Range
  private :lazy
  def go = lazy.to_a
end
try { HiddenLazy.new(1, 3).go }
try { HiddenLazy.new(1, 3).lazy.to_a }
class ShownLazy < Range
  private :lazy, :each
  public :lazy
end
try { ShownLazy.new(1, 3).lazy.first(2) }
try { ShownLazy.new(1, 3).send(:lazy).to_a }
