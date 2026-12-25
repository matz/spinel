# A splat of a parameter that one call types as a String and another call
# (with an Array read out of a Hash) widens: the splat spreads the Array.
H = { a: 1, b: 2, c: 3 }
STATE = {}
def rme(names)
  results = {}
  H.each { |k, v| results[k] = v if Array(names).include?(k) }
  results.slice(*names)
end
STATE[:names] = [:a, :c]
p rme(STATE[:names])
p rme(:b)
rme("s".freeze) if ARGV.size > 99
def pick(k) = { 5 => 1, "s" => 2 }.fetch(*k)
p pick(5), pick("s")
S = {}
S[:k] = [5]
p pick(S[:k])
