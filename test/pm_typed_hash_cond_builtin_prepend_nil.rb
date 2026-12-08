# Pattern matching a nullable object whose deconstruct_keys returns a typed
# Integer-valued hash against an alternation with uncertain module membership
# must guard the hash fetch with the presence/non-null condition so nil
# subjects fail the pattern cleanly without fetching from a NULL hash.
module MaybeInt; end

class Integer
  prepend MaybeInt if ARGV.empty?
end

class StrHashBox
  def initialize(k, v)
    @k = k
    @v = v
  end

  def deconstruct_keys(_keys)
    h = {}
    h[@k] = @v
    h
  end
end

class SymHashBox
  def initialize(v)
    @v = v
  end

  def deconstruct_keys(_keys)
    { x: @v }
  end
end

def match_str_box(obj)
  case obj
  in { x: MaybeInt } | { y: MaybeInt }
    :matched
  else
    :miss
  end
end

def match_sym_box(obj)
  case obj
  in { x: MaybeInt } | { y: MaybeInt }
    :matched
  else
    :miss
  end
end

nil_str = ARGV.size > 10 ? StrHashBox.new("x", 1) : nil
nil_sym = ARGV.size > 10 ? SymHashBox.new(1) : nil
p match_str_box(nil_str)
p match_str_box(StrHashBox.new("x", 1))
p match_sym_box(nil_sym)
p match_sym_box(SymHashBox.new(1))
