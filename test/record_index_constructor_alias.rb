# The alias captures the original [] before the override. Construction
# through it must bypass both the replacement [] and the unrelated new.
Pair = Struct.new(:value)
class Pair
  class << self
    alias build []
    def [](n) = build(n + 1)
    def new(n) = :custom
  end
end

p Pair[4].value
p Pair.build(6).value
p Pair.new(7)

Entry = Data.define(:value)
class Entry
  class << self
    alias_method :original, :[]
    def [](n) = original(n * 2)
  end
end
p Entry[5].value
p Entry.original(3).value

Other = Struct.new(:value)
class << Other
  alias new []
  def [](n) = n * 2
end
p Other[3]
p Other.new(4).value

Saved = Struct.new(:value)
class << Saved
  alias original []
  alias [] new
end
p Saved[3].value
p Saved.original(9).value

Wrapped = Struct.new(:value) do
  class << self
    alias saved []
    def [](n) = saved(n + 1)
  end
end
p Wrapped.saved(2).value
p Wrapped[3].value

Inline = Data.define(:value)
class << Inline; alias saved []; def [](n) = saved(n + 1); end; p Inline[2].value
