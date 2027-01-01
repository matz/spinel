# spinel: rbs-seed-check
# spinel: int64
# to_i behind is_a?(Integer) answers an Integer: not the to_i of a class of the
# program's own, nor a Bignum that only a writer nothing calls makes. A reader
# named `method`, called with no argument, takes no Method by a run-time name.
class GuardedFlags
  attr_reader :v

  def initialize = @v = 0

  def flags=(n)
    @v = n + 2**64
  end
end

class GuardedRoute
  attr_reader :method

  def initialize(m) = @method = m
end

class GuardedBox
  def initialize = @value = nil

  def to_i = @value || 0
end

module GuardedToI
  @publisher = nil
  def self.publisher=(c)
    @publisher = c
  end

  def self.publish(stream)
    pub = @publisher
    return 0 if pub.nil?

    sent = pub.call(stream)
    sent.is_a?(Integer) ? sent.to_i : 0
  end
end

class GuardedRec
  def call(_stream) = 7
end

p GuardedFlags.new.v
[GuardedRoute.new("GET"), GuardedFlags.new].each { |r| p r.method if r.is_a?(GuardedRoute) }
p GuardedBox.new.to_i
GuardedToI.publisher = lambda { |s|
  s.length
}
p GuardedToI.publish("abc")
GuardedToI.publisher = GuardedRec.new
p GuardedToI.publish("abc")
GuardedToI.publisher = ->(_s) { GuardedBox.new }
p GuardedToI.publish("abc")
GuardedToI.publisher = ->(_s) { :queued }
p GuardedToI.publish("abc")
