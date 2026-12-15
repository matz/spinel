# merge, merge! and update take an object that has to_hash

class P
  def initialize(h) = @h = h
  def to_hash = @h
end

class Bad
  def to_hash = 1
end

h = { a: 1 }
p h.merge(P.new({ b: 2 }))
p h
p h.merge!(P.new({ b: 2 }))
p h
p h.update(P.new({ a: 5 }), P.new({ c: 3 }))
p h.merge(P.new({ a: 9 })) { |k, x, y| x + y }
begin
  h.merge(Bad.new)
rescue TypeError => e
  p e.message
end
begin
  h.merge(Object.new)
rescue TypeError => e
  p e.message
end

# replace
r = { z: 0 }
p r.replace(P.new({ b: 2 }))
p r
begin
  r.replace(Bad.new)
rescue TypeError => e
  p e.message
end
begin
  r.replace(Object.new)
rescue TypeError => e
  p e.message
end

# to_hash of an Array subclass, a singleton to_hash, a private to_hash
class ArrWithHash < Array
  def to_hash = { arr: 1 }
end
p({}.merge(ArrWithHash.new))
single = Object.new
def single.to_hash = { single: 2 }
p({}.merge(single))
class PrivHash
  private def to_hash = { priv: 3 }
end
p({}.merge(PrivHash.new))

# a return from a proc inside to_hash leaves the method
class ProcHash
  def initialize(pr) = @pr = pr
  def to_hash = @pr.call
end
def outer_merge(kind)
  pr = proc { return :done }
  case kind
  when :merge then {}.merge(ProcHash.new(pr))
  when :merge! then {}.merge!(ProcHash.new(pr))
  when :update then {}.update(ProcHash.new(pr))
  when :replace then {}.replace(ProcHash.new(pr))
  end
  :not_reached
end
p [:merge, :merge!, :update, :replace].map { |k| outer_merge(k) }

# a to_hash that freezes the receiver
class FreezeHash
  def initialize(h) = @h = h
  def to_hash = (@h.freeze; { a: 1 })
end
[:merge!, :update].each do |m|
  h = {}
  begin
    h.send(m, FreezeHash.new(h))
  rescue FrozenError => e
    p [m, e.class, h]
  end
end
