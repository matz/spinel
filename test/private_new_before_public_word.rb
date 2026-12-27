# A word that makes `new` private or public holds from where it runs, for the class and the classes below it.
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
class K
  def x = self.class.name
  class << self; private :new; end
end
class L < K
  def self.mk = L.new
end
class M < L; end
class N1 < M; end
def go
  t { K.new.x }
  t { L.new.x }
  t { M.new.x }
  t { N1.new.x }
  [K, L, M, N1].each { |c| t { c.new.x } }
end
t { L.mk.x }
go
class L; public_class_method :new; end
t { L.mk.x }
go
if ARGV.empty?
  class N1
    class << self
      protected :new
    end
  end
end
go
t { N1.new.x }
class K; public_class_method :new; end
class M; private_class_method :new; end
go
t { M.new.x }
t { K.new.x }
class Z; def x = 1; end
class Z; private_class_method :new if ARGV.size > 5; end
t { Z.new.x }
class Z; private_class_method :new if ARGV.size < 5; end
t { Z.new.x }
class Ka
  private_class_method :new
  attr_reader :x
  def initialize(*a, k: 0, &b) = @x = [a, k, b ? b.call : nil]
end
class La < Ka; end
class O; def x = :o; end
def mk(c, *a) = c.new(*a)
def mk1(c) = c.new(p(1), k: p(2)) { 3 }
def mk0(c) = c.new
def go2
  [Ka, La, O].each { |c| t { mk0(c).x } }
  [Ka, La].each { |c| t { mk(c, 1, 2).x } }
  [Ka, La].each { |c| t { mk1(c).x } }
  t { Ka.new(p(5)).x }
  t { La.new(6) { 7 }.x }
  t { a = [Ka.new, La.new]; a.size }
end
go2
if ARGV.size == 0
  class Ka; public_class_method :new; end
end
go2
class La
  private_class_method :new
end
go2
s = Struct.new(:a)
class P3 < Struct.new(:a, :b)
  private_class_method :new
  def self.build(*a) = new(*a)
end
t { P3.new(1, 2).a }
t { P3.build(1, 2).a }
if ARGV.empty? then class P3; public_class_method :new; end end
t { P3.new(1, 2).a }
def pp3 = P3.new(3, 4)
t { pp3.b }

class Later
  private_class_method :new
  def self.instance = @i ||= new
  def x = 7
end
t { Later.instance.x }
t { Later.method(:new).call.x }
t { Later.send(:new).x }
t { Later.public_send(:new).x }
t { [1].map { Later.new.x } }
class Later; public_class_method :new; end
t { [1].map { Later.new.x } }

class Items < Array; private_class_method :new; end
t { Items.new(3).size }
class Items; public_class_method :new; end
t { Items.new(3).size }

Pt = Data.define(:a, :b)
class Pt; private_class_method :new; end
t { Pt.new(1, 2) }
class Pt; public_class_method :new; end
t { Pt.new(a: 1, b: 2) }
