# A yielding == whose &b only a block run in place reads: Array#include?
# runs it through the runtime operator hook, which calls its proc form
class Pt
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o, &b)
    yield if b
    [1].each { b&.call(1) }
    o.is_a?(Pt) && v == o.v
  end
end
p [Pt.new(2)].include?(Pt.new(2))
