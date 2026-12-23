# A Method of a name a module defines in both a begin and its rescue, on a
# class whose superclass has a private method of the name: the Method takes
# the version that ran, as a call does

class Base
  def h(v) = "base:#{v}"
  private :h
end

module Pub
  begin
    Integer("1")
    def h(v) = "pub:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
end

class A < Base
  include Pub
end

class B < A; end

p A.new.method(:h).call(1)
p B.new.method(:h).call(2)
p A.new.public_method(:h).call(3)
m = A.new.method(:h)
p m.owner, m.arity
p A.new.h(4)
