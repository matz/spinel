# A call whose receiver holds only instances reaches no class method of the
# same name: list[0] is an Entry, so Frag.matches? and the Sel#kind it calls
# are not compiled, though Frag is named.
# absent: sp_Frag_s_matches_p
# absent: sp_Sel_kind
class Sel
  def initialize(k)
    @k = k
  end

  def kind
    @k
  end
end

class Frag
  def self.parse(t)
    Sel.new(t)
  end

  def self.matches?(m)
    m.kind == "all"
  end
end

class Entry
  def matches?(name)
    name == "x"
  end
end

list = [Entry.new]
p list[0].matches?("x")
p Frag.name
p Frag.parse("all").class
