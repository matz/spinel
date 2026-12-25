# A capture of << given to an iterator, and a Method call of push, whose
# values fit the Array keep the Array of Integers it is.
src = [1, 2, 3]
out = [0]
src.each(&out.method(:<<))
t = [1]
t.method(:push).call(3)
p out.sum + t.sum
