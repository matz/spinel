# `def initialize(...) = super(...)` of a builtin's subclass hands on what each new passes, whatever their counts.
class E1aa < StandardError
  def initialize(...) = super(...)
end
p E1aa.new.message, E1aa.new("x").message
begin
  raise E1aa, "q"
rescue => e
  p e.message
end
class Mbb < StandardError
  def initialize(...)
    super
    @t = 1
  end
  attr_reader :t
end
p Mbb.new.message, Mbb.new("x").message, Mbb.new("y").t
begin; raise Mbb; rescue => e; p e.message; end
Scc = Struct.new(:a, :b, keyword_init: true) do
  def initialize(...)
    super(...)
    self.b ||= 9
  end
end
p Scc.new(a: 1), Scc.new(a: 1, b: 2), Scc.new
class Sdd < Struct.new(:a, :b)
  def initialize(...)
    super
    self.b ||= 9
  end
end
p Sdd.new(1), Sdd.new(1, 2), Sdd.new
class Aee < Array
  def initialize(...)
    super(...)
    push(0)
  end
end
p Aee.new, Aee.new(2), Aee.new(2, 7), Aee.new(2) { |i| i }, Aee.new([5])
class Hff < Hash
  def initialize(...)
    super(...)
    self[:z] = 1
  end
end
p Hff.new, Hff.new(5)[:q], Hff.new { |h, k| k.to_s }[:w], Hff.new(capacity: 4)
class Sgg < String
  def initialize(...) = super(...)
end
p Sgg.new, Sgg.new("a"), Sgg.new("b", capacity: 10)
Shh = Struct.new(:a, :b) do
  def initialize(...)
    super(...)
    self.b ||= 7
  end
end
p Shh.new(a: 1, b: 2), Shh.new(1), Shh.new(*[1, 2])
class Eii < StandardError
  attr_reader :code
  def initialize(code, ...)
    @code = code
    super(...)
  end
end
p Eii.new(1).message, Eii.new(2, "m").message, Eii.new(3).code
begin
  raise Eii.new(4, "z")
rescue Eii => e
  p e.code, e.message
end
class Ejj < StandardError
  def initialize(...) = super(...)
end
class E2jj < Ejj
  def initialize(a, b = "d") = super("#{a}#{b}")
end
p E2jj.new(1).message, E2jj.new(1, 2).message, Ejj.new.message, Ejj.new(:s).message
x = [Ejj, E2jj][ARGV.size]
p x.new.message
begin
  raise E2jj.new(3), cause: nil
rescue => e
  p e.message
end
class Akk < Array
  def initialize(...) = super
end
a = [3, 1]
p Akk.new(*a), Akk.new(*[]), Akk.new([1, 2])
p((Akk.new(1, 2, 3) rescue $!.class))
Sll = Struct.new(:a, :b, keyword_init: true) do
  def initialize(...)
    super
  end
end
p Sll.new(a: 1), Sll.new(b: 2), Sll.new
class Tll < Sll
  def initialize(...)
    super(...)
    self.a ||= 5
  end
end
p Tll.new, Tll.new(b: 1)
class Nmm < NameError
  def initialize(...) = super(...)
end
p Nmm.new("m").message, Nmm.new("m", :n).name
