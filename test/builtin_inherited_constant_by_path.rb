# A constant the program puts in a builtin class, or in a module it mixes into
# one, read by path through a builtin class below it.
begin
  p Integer::Q
rescue NameError => e
  puts e.message
end
module M
  Q = 4
  class K; def hi = :nested; end
end
class K; def hi = :top; end
Q = 5
LIM = 50
class Numeric
  include M
  LIM = 3
  class Deep; def hi = :deep; end
end
p Integer::Q, Float::Q, Rational::Q, Numeric::Q
p Integer::LIM, ::Float::LIM
p Integer::K.new.hi, Float::Deep.new.hi
p defined?(Integer::Q), defined?(Integer::NONE)
p Integer.const_get(:Q)

# the class's own constant comes first, the program's or Ruby's
module MaxMod; MAX = 1; OWN = 2; end
class Numeric; include MaxMod; end
class Integer; OWN = 6; end
module N; Q = 7; end
class Float; include N; end
p Integer::OWN, Float::OWN, Float::MAX > 1, Integer::MAX, Float::Q

# other classes, and modules of Ruby's
class StandardError; include M; end
class IO; TAG = "io"; end
module Comparable; CMP = 8; end
module Enumerable; ENU = 9; end
p ArgumentError::Q, File::TAG, String::CMP, Integer::CMP, Array::ENU, Hash::ENU

Numeric::VIA = "path"
Numeric.include(Module.new)
module Late; MIXED = :mixed; end
Numeric.include Late
p Integer::VIA, Float::MIXED

class ::Numeric; ROOTED = :rooted; end
module Sent; SENT = :sent; end
Numeric.send(:include, Sent)
p Integer::ROOTED, Integer::SENT

# in a method, written ahead of the constant
def later = Integer::LATE
class Numeric; LATE = :late; end
p later

# a class of that name nested where the path is written is another one
module App
  class Integer; end
  def self.q = (Integer::Q rescue "none")
  def self.root = ::Integer::Q
end
p App.q, App.root
module Outer
  class Numeric; Q = 9; LIM = 90; end
  def self.q = [Float::OWN, Rational::Q, defined?(Rational::LIM), Rational::LIM]
end
p Outer.q
module Lib; end
class Lib::Complex; Q = 10; end
module Lib
  def self.q = Complex::Q
end
p Lib.q
begin
  String::Q
rescue NameError => e
  puts e.message
end
