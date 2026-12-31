# A `&blk` of a local: a mutator whose value is read, a Kernel function with a list whose length the run time knows,
# and a value that is no block, whose TypeError comes ahead of the call's own errors.
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
n = ARGV.size
bad = 5
nb = [nil, 6][n]
pb = [proc { }, nil][n]
ib = [6, nil][n]
blk = proc { 7 }

l = [1]
e { l.push(2, &pb) }
e { l.unshift(3, &nb) }
e { l.push(4, &ib) }
e { l.push(*[8, 9], &pb) }
p l

one = n == 0 ? [0] : [1, 2]
two = n == 0 ? [0, 1, 2, 3] : [1]
e { sleep(*one, &blk) }
e { sleep(*one, &bad) }
e { sleep(*two, &blk) }
e { sleep(*two, &bad) }
e { sleep(*two, &ib) }
e { Integer(*["12", 8].first(n + 2), &blk) }
e { raise(*["x"].first(n + 1), &blk) }
e { catch(*two, &blk) }
e { Math.sqrt(*two, &bad) }
e { Math.sqrt(*two, &blk) }
e { Kernel.rand(*two, &ib) }
def own(a, &b)
  b = 5 if a.size == 4
  sleep(*a, &b)
end
e { own(two) }
e { own(one) }

def s(x) = (puts "arg #{x}"; x)
e { raise(ArgumentError, "x#{n}", &bad) }
e { raise(ArgumentError, "x#{n}", &nb) }
e { Integer("1#{n}", &ib) }
e { sleep(s(0), &ib) }
e { sleep(s(0), &nb) }
begin
  raise(ArgumentError, "y#{n}", &bad)
rescue => x
  p x
end
