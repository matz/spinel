# A visibility word that runs late changes what a pattern sees from there on, for the classes it runs on alone.
# A module's word, a word of an inherited class method, a word that raises at a later name, a method removed and
# defined again, and one deconstruct call per case.

puts "-- 1"
class CT1
  def deconstruct = [1]
  remove_method :deconstruct
  def deconstruct = [1]
end
x = CT1.new
p((x in [1]))
class CT1
  private :deconstruct
end
p((x in [1]))

puts "-- 2"
class CT2
  def deconstruct = [1]
  private :deconstruct
end
x = CT2.new
p((x in [1]))
begin
  CT2.class_eval { public :deconstruct, :missing }
rescue NameError => e
  p e.class
end
p((x in [1]))

puts "-- 3"
class ShiftyT3
  def initialize; @n = 0; end
  def deconstruct
    @n += 1
    [@n, 2].first(1) + [1]
  end
  attr_reader :n
end
x = ShiftyT3.new
r = case x
    in [9, 9] then :a
    in [1, b] then [:b, b]
    else :none
    end
p r, x.n
class ShiftyT3
  private :deconstruct
end
p((x in [_, _]))

puts "-- 4"
module MT4
  def deconstruct = [1]
  def deconstruct_keys(k) = {a: 1}
end
class CT4
  include MT4
end
x = CT4.new
p((x in [1]), (x in {a: 1}))
module MT4
  private :deconstruct, :deconstruct_keys
end
p((x in [1]), (x in {a: 1}))

puts "-- 5"
class AT5
  def deconstruct = [1]
  def self.hide; private :deconstruct; end
  def self.show; public :deconstruct; end
end
class BT5 < AT5; end
class DT5 < BT5; end
class ET5 < AT5; end
l = [AT5.new, BT5.new, DT5.new, ET5.new]
s = ->{ p l.map { |x| (x in [1]) } }
s.()
DT5.hide; s.()
BT5.hide; s.()
DT5.show; s.()
AT5.hide; s.()
ET5.show; s.()
AT5.show; s.()

puts "-- 6"
module MT6
  def deconstruct = [1]
  def deconstruct_keys(k) = {a: 1}
end
module NT6
  include MT6
end
class CT6; include MT6; end
class DT6 < CT6; end
class FT6; include NT6; end
class GT6
  include MT6
  def deconstruct = [1]
end
l = [CT6.new, DT6.new, FT6.new, GT6.new]
s = ->{ p l.map { |x| [(x in [1]), (x in {a: 1})] } }
s.()
module MT6
  private :deconstruct
end
s.()
class CT6; public :deconstruct; end
s.()
class DT6; private :deconstruct_keys; end
s.()
module MT6; public :deconstruct; private :deconstruct_keys; end
s.()
class DT6; public :deconstruct_keys; end
s.()

puts "-- 7"
module MT7
  def deconstruct = [1]
  private :deconstruct
end
class CT7; include MT7; end
x = CT7.new
p((x in [1]))
class CT7; public :deconstruct; end
p((x in [1]))
module PT7
  def deconstruct = [2]
end
class QT7
  prepend PT7
  def deconstruct = [1]
end
q = QT7.new
p((q in [2]))
class QT7; private :deconstruct; end
p((q in [2]))
module PT7; private :deconstruct; end
p((q in [2]))

puts "-- 8"
class CT9
  def deconstruct = [1]
  def deconstruct_keys(k) = {a: 1}
  def other = 1
  private :deconstruct_keys
end
x = CT9.new
s = ->{ p [(x in [1]), (x in {a: 1})] }
s.()
CT9.class_eval { private [:deconstruct, :other]; public "deconstruct_keys" }
s.()
if ARGV.empty?
  class CT9; public :other, :deconstruct; end
end
s.()
unless ARGV.empty?
  class CT9; private :other, :deconstruct; end
end
s.()
begin
  class CT9; private :deconstruct, :zork; end
rescue NameError => e
  p e.name
end
s.()
begin
  class CT9; public :zork, :deconstruct; end
rescue NameError => e
  p e.name
end
s.()
CT9.send(:public, :deconstruct)
s.()

puts "-- 9"
class CT10
  def deconstruct = [1]
  undef deconstruct
  def deconstruct = [2]
end
class DT10 < CT10
  undef_method :deconstruct
end
class FT10 < CT10
  def deconstruct = [3]
  remove_method :deconstruct
end
l = [CT10.new, DT10.new, FT10.new]
s = ->{ p l.map { |x| (x in [_]) } }
s.()
class FT10; private :deconstruct; end
s.()
class CT10; private :deconstruct; end
s.()
class FT10; public :deconstruct; end
s.()

puts "-- 10"
class CT11
  attr_reader :n
  def initialize; @n = 0; end
  def deconstruct; @n += 1; [@n, 2]; end
  def hide; CT11.send(:private, :deconstruct); self; end
end
x = CT11.new
v = [x, CT11.new, 3]
r = v.map do |y|
  case y
  in [0, 2] then :z
  in [1, 3] then :a
  in [1, 2] then :b
  in Integer then :i
  end
end
p r, v[0].n, v[1].n
y = CT11.new
r = case y
    in [9, *] then :f
    in [1, 7] | [2, 7] => w then 1
    in [Integer => q, 2] then q
    end rescue p($!.class)
p r
class CT11; private :deconstruct; end
r = (case y
    in [1, 3] then :a
    in [1, 2] then :b
    end) rescue p($!.class)
p y.n

puts "-- 11"
module MX1; def deconstruct = [1]; end
class CX1; def deconstruct = [1]; end
x = CX1.new
module MX1; private :deconstruct; end
p((x in [1]))
class CX1; prepend MX1; end

puts "-- 12"
module MX2
  def deconstruct = [1]
  private :deconstruct
end
class PX2; def deconstruct = [1]; end
class CX2 < PX2; end
SX2 = Struct.new(:a)
x = CX2.new; s = SX2.new(1)
p((x in [1]), (s in [1]))
class CX2; include MX2; end
class SX2; include MX2; end

puts "-- 13"
module MX3
  def deconstruct = [1]
  private :deconstruct
end
class CX3; end
x = CX3.new
p((x in [1]))
class CX3; include MX3; end
p((x in [1]))
module NX3; def deconstruct = [1]; end
class DX3
  def deconstruct = [2]
  prepend NX3
end
d = DX3.new
p((d in [1]))
module NX3; private :deconstruct; end
p((d in [1]))

puts "-- 14"
module MY1
  def deconstruct = [1]
  private :deconstruct
end
class CY1; prepend MY1; end
x = CY1.new
p((x in [1]))
class CY1; prepend MY1; end

puts "-- 15"
module MY2; def deconstruct = [1]; end
class PY2; def deconstruct = [1]; end
class CY2 < PY2
  def deconstruct = [1]
  private :deconstruct
end
x = CY2.new
p((x in [1]))
class CY2; include MY2; end

# a first private def that runs after the match leaves the match before it alone
puts "-- 16"
class PZ1; def deconstruct = [1]; end
class CZ1 < PZ1; end
x = CZ1.new
p((x in [1]))
class CZ1
  private def deconstruct = [1]
end
SZ1 = Struct.new(:a)
sz = SZ1.new(1)
p((sz in [1]))
class SZ1
  private def deconstruct = [1]
end
module MZ1; end
class CZ2 < PZ1; include MZ1; end
x = CZ2.new
p((x in [1]))
module MZ1
  private def deconstruct = [1]
end
module MZ2; def deconstruct_keys(k) = {a: 1}; end
class CZ3; include MZ2; end
x = CZ3.new
p((x in {a: 1}))
class CZ3
  protected def deconstruct_keys(k) = {a: 1}
end
class CZ4; end
x = CZ4.new
p((x in [1]))
class CZ4
  private def deconstruct = [1]
end
p((x in [1]))

# ...a def in a prepended module, and a def with a word after it in a Struct
puts "-- 17"
module MW1; end
class CW1; prepend MW1; def deconstruct = [1]; end
xw1 = CW1.new
p((xw1 in [1]))
module MW1
  private def deconstruct = [1]
end
SW1 = Struct.new(:a)
xw2 = SW1.new(1)
p((xw2 in [1]))
class SW1
  def deconstruct = [1]
  private :deconstruct
end
# the method of a prepended module, or of one that it includes, stands ahead of the class's word
module MW2; def deconstruct = [1]; end
module MW3; include MW2; end
class CW2; prepend MW3; end
xw3 = CW2.new
p((xw3 in [1]))
class CW2
  def deconstruct = [2]
  private :deconstruct
end
p((xw3 in [1]))
class CW3; prepend MW2; private :deconstruct if ARGV.size > 5; end
p((CW3.new in [1]))
