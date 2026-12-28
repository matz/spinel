# The object a delegator holds is of one class for some rounds of the
# inference and of several after them: its send still reaches the
# method_missing of the class the later rounds add.
class Plain
end

class Delegator
  def initialize(t = nil) = @t = t
  def method_missing(n, *a, **k, &b) = @t ? @t.send(n, *a, **k, &b) : [n, a, k, b&.call(9)]
end

BLOCKS = [method(:Integer)]
NAMES = %i[one]
BLOCKS.each do |t|
  NAMES.each do |n|
    [Delegator.new(Plain.new)].each do |r|
      r.send(n, z: 2, &t)
    rescue NoMethodError => e
      p e.message
    end
    [Delegator.new(Delegator.new)].each { |r| p r.send(n, 1, z: 2, &t) }
  end
end
