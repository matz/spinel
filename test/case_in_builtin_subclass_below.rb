# An instance of an Array or a Hash subclass is matched as its container, unless
# its own class, one below the class it is known by, has a #deconstruct or a
# #deconstruct_keys; and the pattern's constant is asked once, ahead of the
# values the pattern names.
class List < Array
  def look
    case self
    in [1] then :raw
    else :own
    end
  end
end
class Nines < List; def deconstruct = [9, 8]; end
class Below < Nines; end
class Wrong < List; def deconstruct = 5; end
def look_at(w)
  case w
  in [1] then :raw
  else :own
  end
end
list = List.new([1])
nines = Nines.new([1])
p list.look, nines.look, Below.new([1]).look
p look_at(list), look_at(nines)

def kind(w)
  case w
  in Nines[a, b] then [:nines, a, b]
  in List[a] then [:list, a]
  in [*, 1, *rest] then [:find, rest]
  in [] then :empty
  end
end
[List.new([7]), nines, Below.new([2]), List.new, List.new([3, 1, 4])].each { |w| p kind(w) }
begin
  kind(Wrong.new([1]))
rescue TypeError => e
  puts e.message
end

class Opts < Hash
  def look
    case self
    in { x: 1 } then :raw
    else :own
    end
  end
end
class Twos < Opts; def deconstruct_keys(_keys) = { x: 2 }; end
class Other < Opts; end
opts = Opts.new
opts[:x] = 1
twos = Twos.new
twos[:x] = 1
p opts.look, twos.look

# the constant first
def tick = (puts "tick"; 1)
case opts
in Other[x: ^(tick)] then p :other
in Opts[x: ^(tick)] then p :opts
end
case list
in Nines[^(tick)] then p :nines
in List[^(tick)] then p :list
end

# the constant once, where nothing matches too
class Asked < Array
  def self.===(_o) = (puts "asked"; true)
end
asked = Asked.new([1, 2])
begin
  case asked
  in Asked[_] then p 1
  end
rescue NoMatchingPatternError => e
  p e.class
end
