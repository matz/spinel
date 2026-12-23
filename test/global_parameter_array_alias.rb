# A global keeps the caller's Array, including when a second global
# makes the first one's representation more general.
$items = [nil]
def keep(items)
  $items &&= items
  nil
end
a = [1]
keep(a)
a << 4
p $items, a.equal?($items)

def retain(xs)
  $src = xs
  $dst = [nil]
  $dst = nil
  $dst &&= $src
  xs << 2
  p $src, $dst
end
retain([1])
