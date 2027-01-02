# An alias in a Struct or Data class of a builtin of its own that the program defines nowhere
S = Struct.new(:a, :b) do
  alias h to_h
  alias_method :l, :to_a
  alias names members
  alias count_of size
  alias at_path dig
  alias pick values_at
  alias get []
  alias set []=
  alias only select
  private :to_h
end
s = S.new([7], 2)
p s.h, s.l, s.names, s.count_of, s.at_path(:a, 0), s.pick(1, 0), s.get(:b)
s.set(:b, 5)
p s, s.only { |x| x == 5 }
begin; s.to_h; rescue NoMethodError => e; puts e.message; end
class T < Struct.new(:x)
  alias hh to_h
  private :hh
  def text = "T#{hh}"
end
puts T.new(1).text
begin; T.new(1).hh; rescue NoMethodError => e; puts e.message; end
class W < Data.define(:q, :r)
  alias copy with
  alias pairs to_h
  private :with
end
w = W.new(q: 1, r: 2)
p w.copy(q: 2), w.copy, w.pairs
begin; w.copy(z: 2); rescue ArgumentError => e; puts e.message; end
# a member of the name is what the alias binds
M = Struct.new(:size, :a) { alias z size }
p M.new(9, 1).z
