# A constant alias of Range that the program rebinds, or reads from another lexical scope, does not make a
# class header reopen Range: the class stays the program's own, and a splat of a Range keeps Range#to_a.
def f(v) = [*v]

# the last write before the header binds it
class Own1; end
R1 = Range
R1 = Own1
class R1; def to_a = [:own1]; end

# each step of a chain reads the binding where that step's write runs
class R2; end
A2 = R2
R2 = Range
class A2; def to_a = [:own2]; end

module M7
  class R; end
  A = R
  R = Range
  class A
    def to_a = [:own7]
  end
end

# a rooted path is read from the top level
module N3; class X; end; end
module M3
  module N3; X = Range; end
  R = ::N3::X
end
class M3::R
  def to_a = [:own3]
end

# a qualified header opens one lexical scope, not each of its prefixes
class R6; end
module M6
  R6 = Range
  module N; end
end
module M6::N
  A = R6
end
class M6::N::A
  def to_a = [:own6]
end

# a qualified write's first segment is looked up where it is written: N has no M, so this is the top level's M::R
class Own8; end
module M8; R = Range; end
module N8; M8::R = Own8; end
class M8::R; def to_a = [:own8]; end

# many writes that may keep the same alias: each one is read once
class Own9; end
R9 = Own9
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
R9 = R9 if ARGV.empty?
class R9; def to_a = [:own9]; end

p f(1..3)
p [R1.new.to_a, A2.new.to_a, M7::A.new.to_a, M3::R.new.to_a, M6::N::A.new.to_a, M8::R.new.to_a, R9.new.to_a]
