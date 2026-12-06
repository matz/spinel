# A local a define_method block closes over is written there too: the
# block's scope is its own, but the write lands in the def's slot
# (Scope.env_host), so a bit operation on the local counts it. Here it
# stores a typed Array's index answer that is nil, and nil's & | ^ answer
# false or true. (array_index_answer_never_nil_bit_recv: a local whose
# every write is never nil leaves the answers an Integer.)
class K
  def self.run
    x = 1
    define_singleton_method(:write) { x = [1].index(2) }
    write
    x & 1
  end

  def self.run2
    y = 2
    define_singleton_method(:write2) { y = [1].index(3) }
    write2
    y | 1
  end

  def self.kept
    z = 3
    define_singleton_method(:write3) { z = [1].index(1) }
    write3
    z ^ 1
  end
end

p K.run
p K.run2
p K.kept
