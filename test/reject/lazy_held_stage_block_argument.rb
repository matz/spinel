# spinel: reject-lazy: a lazy chain held in a local with a stage given this block argument
# A stage's argument writes the instance variable, which CRuby reads after it:
# only the chain's source is held ahead of the handler, not its stages.
class Source
  def start
    @f = proc { |x| x * 100 }
    1
  end
  def go
    @f = proc { |x| x + 1 }
    l = [1].lazy.take(start).map(&@f)
    l.to_a
  end
end
p Source.new.go
