def update(h, other, &blk)
  h.merge!(other, &blk)
end
a = $a = [1]
b = $b = [1]
h = {a => 1}
update(h, {b => 2}) { |k,old,v| p k.equal?($a), k.equal?($b); v }
p h
