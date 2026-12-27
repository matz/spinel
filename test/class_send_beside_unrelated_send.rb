# spinel: int64
# A class's own `send` answers no send on another class: what
# `K.__send__(:send, :redefine)` runs is K.redefine.
class Other
  def self.send(*names) = names.size
end

class K
  def m = :old
  def n = :old

  def self.redefine
    def m = :made
    nil
  end

  def self.hide
    private :n
    nil
  end
end

def ask(k) = k.m
def ask_n(k)
  k.n
rescue NoMethodError
  :hidden
end

p Other.send(:x, :y)
k = K.new
p ask(k), k.m, ask_n(k)
K.__send__(:send, :redefine)
p ask(k), k.m, ask_n(k)
K.send(:hide)
p ask(k), k.m, ask_n(k)
