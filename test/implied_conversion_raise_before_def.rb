# A block argument's to_proc and a double splat's to_hash, run before the
# class defines the method, raise CRuby's TypeError naming the object's
# class; after the def they convert.
class Dbl
end
class Opts
end
class SubOpts < Opts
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

def run_all(label)
  p [label, doubled(Dbl.new)]
  p [label, spread(Opts.new), merged(Opts.new)]
  p [label, sub_spread(SubOpts.new)]
  p [label, both(Dbl.new, Opts.new)]
end

run_all(:before)
class Opts
  def to_hash = {b: 2}
end
run_all(:hash_only)
class Dbl
  def to_proc = proc { |x| x * 10 }
end
run_all(:after)
