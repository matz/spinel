# A zip with an Enumerator, kept in a variable, runs no block until it is forced.
log = []
z = [1, 2].lazy.map { |x| log << x; x }.zip([3, 4].each)
p z.class, log
p z.to_a, log
