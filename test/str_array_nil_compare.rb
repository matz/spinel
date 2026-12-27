# sort, min, max and minmax of an Array of Strings that holds a nil raise the
# ArgumentError the comparison raises; an Array of nils alone, or a lone nil,
# compares nothing with a String and answers.
def maybe(f) = f ? "x" : nil
def try
  p yield
rescue ArgumentError => e
  puts e.message
end
none = maybe(false)
last = ["b", "a"]
last << none
try { last.min }
try { last.max }
try { last.min(2) }
try { last.max(1) }
try { last.min(0) }
try { last.sort }
try { last.sort! }
try { last.minmax }
p last
first = ["b", "a"]
first.unshift(none)
try { first.min }
try { first.max }
try { first.sort }
try { first.minmax }
nils = ["q"]
nils.clear
nils << none
try { nils.min }
try { nils.sort }
nils << none
try { nils.max }
try { nils.sort }
try { nils.minmax }
nils << "z"
try { nils.sort }
full = ["b", "", "a"]
try { full.sort }
try { full.min }
try { full.max(2) }
try { full.minmax }
