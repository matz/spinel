# spinel: gc-minor
# The range itself is fresh even when its endpoints are already live.
def bounds(range, other)
  p range.begin, range.end, other
end

def collect
  GC.start
  [:done]
end

t = Time.at(0).utc
bounds(t.., collect)
bounds(t...t, collect)
bounds(1..2, collect)
