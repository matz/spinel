# A zip kept in a variable, the only chain here that needs the class of held
# Lazys, runs no block until it is forced.
log = []
z = [1, 2].lazy.map { |x| log << x; x }.zip([3, 4])
p z.class, log
p z.to_a, log
