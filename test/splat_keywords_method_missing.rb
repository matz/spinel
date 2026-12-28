# Keywords after a splat reach a method_missing as keywords, whatever count a
# builtin of the name takes.
def value(x) = x

class Missing
  def method_missing(name, *args, **opts, &block) = [name, args, opts, block&.call(4)]
  def respond_to_missing?(*) = true
end

BLOCK = proc { |x| x }

p Missing.new.first(*value([]), k: value(2))
p Missing.new.fetch(*value([1]), k: value(2))
p Missing.new.first(*value([]), k: value(2), &BLOCK)
%w[first last].each do |name|
  p Missing.new.send(name, *value([]), k: value(2))
  p Missing.new.send(name, *value([1, 2]), k: value(3), &BLOCK)
end
