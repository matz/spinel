# A Range read out of a Hash of mixed values through parentheses
# (`(nil; h)[:k]`) is a Range index, as the read of the local is.
h = { k: 1..2, j: 0 }
p [10, 20, 30][(nil; h)[:k]]
p [10, 20, 30][(nil; h)[:j]]
p [10, 20, 30][(h)[:k]]
a = [10, 20, 30]
a[(nil; h)[:k]] = 9
p a
p [10, 20, 30][(nil; { k: 0..1 })[:k]]
