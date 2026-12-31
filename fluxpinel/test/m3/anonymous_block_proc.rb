def capture(&block) = block

def share(&)
  a = capture(&)
  b = capture(&)
  [a.equal?(b), a == b, a.eql?(b), a.hash == b.hash, {a => 1}[b]]
end

p share { 1 }, share, share(&-> { 2 })

def save(&)
  first = capture(&)
  -> { [first.equal?(capture(&)), first == capture(&)] }
end
p save { 3 }.call
def callbacks(&)
  listeners = [capture(&)]
  listeners.delete(capture(&))
  listeners.size
end
p callbacks { 1 }
p 2.times.map { capture { 3 } }.uniq.size
