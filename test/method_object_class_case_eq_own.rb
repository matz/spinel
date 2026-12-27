# The same where another class of the program has a === or a == of its own.
class M; def self.===(o) = o == 3; def self.==(o) = "mine"; end
class S2 < M; end
class A; def ==(o) = 1; def ===(o) = 2; def equal?(o) = 9; end
module IM; def self.===(o) = "im"; end
p M.method(:===).call(3), S2.method(:===).call(3), IM.method(:===).call(1), IO::WaitReadable.method(:===).call(3)
p A.method(:===).call(A.new), A.method(:==).call(A), A.method(:==).call(3), M.method(:==).call(1)
p A.method(:===), A.method(:===).owner, String.method(:===).owner, A.method(:equal?).call(A)
p M.method(:===).owner
[M, A, String].each { |k| p k === "a" }
