# Hash() of an object checks what its to_hash answers
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
class P1; def to_hash = 1; end
class P2; def to_hash = nil; end
class P3; def to_hash = { a: 1 }; end
class P4; def to_hash = [[1, 2]]; end
try(:p1) { Hash(P1.new) }
try(:p2) { Hash(P2.new) }
try(:p3) { Hash(P3.new) }
try(:p4) { Hash(P4.new) }
class Y1; def to_hash = (yield if block_given?; 1); end
class Y2; def to_hash = (yield if block_given?; nil); end
class Y3; def to_hash = (yield if block_given?; { a: 1 }); end
class Y4; def to_hash = (yield if block_given?; [[1, 2]]); end
try(:y1) { Hash(Y1.new) }
try(:y2) { Hash(Y2.new) }
try(:y3) { Hash(Y3.new) }
try(:y4) { Hash(Y4.new) }
class Q1; def to_hash = (yield if block_given?; $n ? { a: 1 } : 1); end
class Q2; def to_hash = $n ? { a: 1 } : nil; end
$n = nil
try(:q1) { Hash(Q1.new) }
try(:q2) { Hash(Q2.new) }
$n = 1
try(:q1) { Hash(Q1.new) }
try(:q2) { Hash(Q2.new) }
class R0; end
class R1; def to_hash(x = 1) = x; end
class R2; def to_hash(x = { b: 1 }) = x; end
class R3; def to_hash = raise(ArgumentError, "no"); end
class R4 < Hash; def to_hash = 3; end
class R5
  def method_missing(n, *) = n == :to_hash ? 5 : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
class R6
  private def to_hash = "s"
end
class R7; def to_hash = Hash.new(4); end
try(:r0) { Hash(R0.new) }
try(:r1) { Hash(R1.new) }
try(:r2) { Hash(R2.new) }
try(:r3) { Hash(R3.new) }
try(:r4) { Hash(R4.new) }
try(:r5) { Hash(R5.new) }
try(:r6) { Hash(R6.new) }
try(:r7) { Hash(R7.new)[:zz] }
try(:k) { Kernel.Hash(R1.new) }
try(:nil) { Hash(nil) }
