# spinel: reject-lazy: a lazy chain held in a local with a stage given this block argument
# The source writes the instance variable, which CRuby reads after it: the
# chain fused where it is forced has no place to keep the Proc of that moment.
class Source
  def items
    @f = proc { |x| x * 100 }
    [1]
  end
  def go
    @f = proc { |x| x + 1 }
    l = items.lazy.map(&@f)
    l.to_a
  end
end
p Source.new.go
