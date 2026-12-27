# `method(:name)` on a boxed value, of a name a module defines: NameError where no builtin value can have the
# module (only plain classes mix it in, or nothing does), and the method where one of them does.

# no class mixes it in
module M1
  def m1 = 1
end
x = [nil, 1][1]
begin
  p x.method(:m1).call
rescue NameError => e
  p e.class
end

# a plain class includes it
module M2
  def m2 = 2
end
class P2
  include M2
end
p P2.new.m2
x = [nil, 1][1]
begin
  p x.method(:m2).call
rescue NameError => e
  p e.class
end

# a plain class prepends it, a String asks
module M3
  def m3 = 3
end
class P3; end
P3.prepend(M3)
x = [nil, 's'][1]
begin
  p x.method(:m3).call
rescue NameError => e
  p e.class
end

# two plain classes, a subclass among them
module M4
  def m4 = 4
end
class P4; include M4; end
class Q4 < P4; end
p Q4.new.m4
x = [nil, [1]][1]
begin
  p x.method(:m4).call
rescue NameError => e
  p e.class
end

# a reopened Integer
module M5
  def m5 = 5
end
class Integer
  include M5
end
x = [nil, 1][1]
begin
  p x.method(:m5).call
rescue NameError => e
  p e.class
end

# Integer.include
module M6
  def m6 = 6
end
Integer.include(M6)
x = [nil, 1][1]
begin
  p x.method(:m6).call
rescue NameError => e
  p e.class
end

# String.prepend
module M7
  def m7 = 7
end
String.prepend(M7)
x = [nil, 's'][1]
begin
  p x.method(:m7).call
rescue NameError => e
  p e.class
end

# a reopened Object
module M8
  def m8 = 8
end
class Object
  include M8
end
x = [nil, 1][1]
begin
  p x.method(:m8).call
rescue NameError => e
  p e.class
end

# the top level
module M9
  def m9 = 9
end
include M9
x = [nil, 1][1]
begin
  p x.method(:m9).call
rescue NameError => e
  p e.class
end

# through another module
module M10
  def m10 = 10
end
module N10
  include M10
end
class Integer
  include N10
end
x = [nil, 1][1]
begin
  p x.method(:m10).call
rescue NameError => e
  p e.class
end

# a reopened Enumerable
module M11
  def m11 = 11
end
module Enumerable
  include M11
end
x = [nil, [1]][1]
begin
  p x.method(:m11).call
rescue NameError => e
  p e.class
end

# a local holding the module
module M12
  def m12 = 12
end
m = M12
Integer.include(m)
x = [nil, 1][1]
begin
  p x.method(:m12).call
rescue NameError => e
  p e.class
end

# send, public_send
module M13
  def m13 = 13
end
Integer.send(:include, M13)
x = [nil, 1][1]
begin
  p x.method(:m13).call
rescue NameError => e
  p e.class
end

# a constant alias
module M14
  def m14 = 14
end
Y14 = M14
Integer.include(Y14)
x = [nil, 1][1]
begin
  p x.method(:m14).call
rescue NameError => e
  p e.class
end

# class_eval
module M15
  def m15 = 15
end
Integer.class_eval { include M15 }
x = [nil, 1][1]
begin
  p x.method(:m15).call
rescue NameError => e
  p e.class
end

# a subclass of String
module M16
  def m16 = 16
end
class Q16 < String
  include M16
end
x = [nil, Q16.new('s')][1]
begin
  p x.method(:m16).call
rescue NameError => e
  p e.class
end

# one plain class and one builtin
module M17
  def m17 = 17
end
class P17; include M17; end
class Integer; include M17; end
p P17.new.m17
x = [nil, 1][1]
begin
  p x.method(:m17).call
rescue NameError => e
  p e.class
end

# a reopened StandardError
module M18
  def m18 = 18
end
class StandardError
  include M18
end
x = [nil, RuntimeError.new][1]
begin
  p x.method(:m18).call
rescue NameError => e
  p e.class
end

# an exception class of the program includes it, another exception asks
module M19
  def m19 = 19
end
class E19 < StandardError
  include M19
end
x = [nil, E19.new][1]
begin
  p x.method(:m19).call
rescue NameError => e
  p e.class
end

# a reopened Numeric
module M20
  def m20 = 20
end
class Numeric
  include M20
end
x = [nil, 1.5][1]
begin
  p x.method(:m20).call
rescue NameError => e
  p e.class
end
