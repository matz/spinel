# defined?(recv.m) answers "method" for a protected m where self is a kind
# of the method's owner, as a call of it there would run

module Ranked
  protected
  def rank = 1
end

class Base
  include Ranked
  attr_reader :peer
  def initialize(peer = nil) = @peer = peer
  def probe(other)
    [defined?(self.secret), defined?(other.secret), defined?(other.hidden),
     defined?(other.shown), defined?(other.rank), defined?(peer.secret),
     defined?(Base.new.secret), defined?(other.nothing)]
  end
  def shown; end
  protected
  def secret; end
  private
  def hidden; end
end

class Derived < Base; end

class Stranger
  def probe(other) = [defined?(other.secret), defined?(other.rank), defined?(other.shown)]
end

o = Base.new(Derived.new)
p o.probe(Derived.new)
p Derived.new(o).probe(o)
p Stranger.new.probe(o)
p [defined?(o.secret), defined?(o.shown), defined?(o.peer.secret)]

class Bare < BasicObject
  def secret; end
end

class Base
  def probe_any(x) = [defined?(x.secret), defined?(nil.secret), defined?(1.secret)]
end
p Base.new.probe_any(Bare.new)
p Base.new.probe_any(Derived.new)
