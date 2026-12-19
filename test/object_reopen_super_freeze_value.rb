# A reopened Object#freeze whose value is not self: a call from an Object
# method, on a typed receiver and on a boxed one.

def side = nil

class Object
  def freeze
    r = super(&side)
    [r.equal?(self), r.frozen?]
  end

  def frz2 = freeze
end

class K; end
p K.new.freeze
p K.new.frz2
p [K.new, 1].first.freeze
p [1..2, 1].first.freeze
