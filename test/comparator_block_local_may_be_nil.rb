# A local that holds the method's own block, which may be nil, handed to
# min, max, minmax or sort as `&t`: with no block the call compares by
# <=>, with one it runs the block.
def fwd_minmax(arr, &b)
  t = b
  b = t
  arr.minmax(&b)
end
def fwd_min(arr, &b)
  t = b
  arr.min(&t)
end
def fwd_max(arr, &b)
  t = b
  arr.max(&t)
end
def fwd_sort(arr, &b)
  t = b
  arr.sort(&t)
end
p fwd_minmax([3, 1, 4])
p fwd_minmax([3, 1, 4]) { |a, b| b <=> a }
p fwd_min([3, 1, 4])
p fwd_min([3, 1, 4]) { |a, b| b <=> a }
p fwd_max(%w[b c a])
p fwd_max(%w[b c a]) { |a, b| b <=> a }
p fwd_sort([3, 1, 4])
p fwd_sort([3, 1, 4]) { |a, b| b <=> a }
