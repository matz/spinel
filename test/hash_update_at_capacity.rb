class CollidingKey
  def initialize(id)
    @id = id
  end

  attr_reader :id
  def hash = 3
  def eql?(other)
    $checks += 1
    other.is_a?(CollidingKey) && id == other.id
  end
end

$checks = 0
h = {}
16.times { |i| h[CollidingKey.new(i)] = i }
h[CollidingKey.new(6)] = :changed
p h.values, h.size
$checks = 0
h[CollidingKey.new(16)] = :added
p $checks
p h.keys.map(&:id), h.values
h.each { |k, v| h[k] = :updated }
p h.values
