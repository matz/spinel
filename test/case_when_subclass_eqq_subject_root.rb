# `when pat`, pat typed as a base class: a fresh subject stays rooted
# across a subclass #=== that lets go of its parameter and collects, so
# the next `when` reads it -- returned, assigned and statement `case`
class Keep
  def ===(o) = false
end

class Drop < Keep
  def ===(o)
    o = nil
    a = []
    2000.times { |i| a << ("z" * 64) + i.to_s }
    GC.start
    false
  end
end

# @rbs (Keep, Integer) -> Symbol
def keep(pat, n)
  case "ab" + n.to_s
  when pat then :pat
  when "ab1" then :ab1
  else :other
  end
end

# @rbs (Keep, Integer) -> Symbol
def keep_value(pat, n)
  r = case "ab" + n.to_s
      when pat then :pat
      when "ab1" then :ab1
      else :other
      end
  r
end

# @rbs (Keep, Integer) -> Symbol
def keep_stmt(pat, n)
  got = :other
  case "ab" + n.to_s
  when pat then got = :pat
  when "ab1" then got = :ab1
  end
  got
end
ks = []
6.times { |i| ks << keep(Drop.new, i % 3) << keep_value(Drop.new, i % 3) << keep_stmt(Drop.new, i % 3) << keep(Keep.new, 1) }
p ks.tally
