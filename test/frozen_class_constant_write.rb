# A constant assigned in a frozen class or module raises once its value has
# run, and the constant keeps what it had.
class Named
  X = 1
end
Named.freeze
begin
  class Named
    X = (puts "value"; 2)
  end
rescue FrozenError => e
  puts e.message
end
p Named::X
begin
  class Named
    FRESH = "new"
  end
rescue FrozenError => e
  puts e.message
end
p Named.const_defined?(:FRESH)

module Inside
  LIST = [1]
  TEXT = +"a"
  freeze
  begin
    LIST = [2]
  rescue FrozenError => e
    puts e.message
  end
  begin
    TEXT = +"b"
  rescue => e
    p e.class
  end
  begin
    p (LIST = [3])
  rescue => e
    p e.class
  end
end
p Inside::LIST, Inside::TEXT
class Free
  X = 1
  X += 1
end
p Free::X

# So does each operator write of one, by its name or by a path.
class Each
  I = 1; F = 1.5; S = "a"; A = [1]; B = false; N = nil; H = {a: 1}; U = +"q"; P = [1, "x"]; Y = :sym
  freeze
  begin; I += (puts "run"; 1); rescue => e; puts e.message; end
  begin; F *= 2; rescue => e; puts e.message; end
  begin; S += "b"; rescue => e; puts e.message; end
  begin; A += [2]; rescue => e; puts e.message; end
  begin; A <<= 3; rescue => e; puts e.message; end
  begin; B ||= true; rescue => e; puts e.message; end
  begin; N ||= 4; rescue => e; puts e.message; end
  begin; N &&= 5; rescue => e; puts e.message; end
  begin; I ||= 7; rescue => e; puts e.message; end
  begin; I &&= 7; rescue => e; puts e.message; end
  begin; U += "z"; rescue => e; puts e.message; end
  begin; P += [2.5]; rescue => e; puts e.message; end
  begin; Z ||= "new"; rescue => e; puts e.message; end
  begin; W ||= 1; rescue => e; puts e.message; end
  begin; I += nil; rescue => e; puts e.class; end
  p I, F, S, A, B, N, U, P, const_defined?(:Z), const_defined?(:W)
end
module Whole
  K = 2
end
Whole.freeze
begin
  module Whole
    K **= 3
  end
rescue FrozenError => e
  puts e.message
end
p Whole::K
begin; Whole::K += 1; rescue => e; puts e.message; end
begin; Whole::Q ||= 1; rescue => e; puts e.message; end
p Whole::K, Whole.const_defined?(:Q)

# The check follows what has run: a freeze ahead in the same body, one a method makes, one a loop comes round to.
class First
  A = 1
  B = [1, 2].freeze
  freeze
  begin; C = 2; rescue => e; puts e.message; end
end
class Via
  def self.lock = freeze
  A = 1
  lock
  begin; B = 2; rescue => e; puts e.message; end
  begin; A += 2; rescue => e; puts e.message; end
end
class Val
  begin
    X = freeze
  rescue => e
    puts e.message
  end
end
def cls(k) = k.freeze
class Arg
  P = 1
  cls(self)
  begin; Q = 1; rescue => e; puts e.message; end
end
class Late; end
2.times do |i|
  begin
    class Late
      R = 1 if false
      S = 1
    end
  rescue => e
    puts e.message
  end
  Late.freeze
end
n = 0
class Again; end
while n < 2
  begin
    class Again
      Z ||= n_ = 5
      W = 6
    end
  rescue => e
    puts e.class
  end
  Again.freeze
  n += 1
end
p Late::S, Again::W, Via::A, First::A
