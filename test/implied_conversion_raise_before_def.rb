# A block argument's to_proc and a double splat's to_hash, run before the
# class defines the method, raise CRuby's TypeError naming the object's
# class; after the def they convert. to_proc's message names the class by
# its own name, to_hash's as the class's to_s answers. An inline block
# argument to a builtin iterator raises the same before the def.
class Dbl
end
class Opts
end
class SubOpts < Opts
end
class Spoof
  def self.to_s = "spoof"
end
class Inl
end

def doubled(f)
  [1, 2].map(&f)
rescue TypeError => e
  e.message
end
def kw(**k) = k
def spread(o)
  kw(**o)
rescue TypeError => e
  e.message
end
def merged(o)
  {a: 1, **o}
rescue TypeError => e
  e.message
end
def sub_spread(o)
  kw(**o)
rescue TypeError => e
  e.message
end
def both(f, o)
  [[3].map(&f), kw(**o)]
rescue TypeError => e
  e.message
end
# (one method per class: each operand has its class's type)
def doubled_spoof(f)
  [1, 2].map(&f)
rescue TypeError => e
  e.message
end
def spread_spoof(o)
  kw(**o)
rescue TypeError => e
  e.message
end

def run_all(label)
  p [label, doubled(Dbl.new)]
  p [label, spread(Opts.new), merged(Opts.new)]
  p [label, sub_spread(SubOpts.new)]
  p [label, both(Dbl.new, Opts.new)]
  p [label, doubled_spoof(Spoof.new), spread_spoof(Spoof.new)]
end

run_all(:before)
begin
  p [1, 2].map(&Inl.new)
rescue TypeError => e
  p [:inline, e.message]
end
class Opts
  def to_hash = {b: 2}
end
run_all(:hash_only)
class Dbl
  def to_proc = proc { |x| x * 10 }
end
class Spoof
  def to_proc = proc { |x| x + 1 }
  def to_hash = {s: 1}
end
run_all(:after)
class Inl
  def to_proc = proc { |x| x + 1 }
end
p [:inline, [1, 2].map(&Inl.new), 2.times.map(&Inl.new)]
