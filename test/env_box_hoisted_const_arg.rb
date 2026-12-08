R = /(\w+)-(\d+)/
K = "SPINEL_ENV_BOX_KEY"
S = :sym
ENV[K] = "from-env"

v = ["x-1", ENV, Hash][ARGV.size]
p v[R, 1]
w = [Hash, ENV, "y-2"][ARGV.size]
p w[R, 2]
e = [ENV, "abc", Hash][ARGV.size]
p e[K]
f = [{K => 1}, ENV, Array][ARGV.size]
p f[K]
g = [Array, ENV, "s"][ARGV.size]
p g[S, 3]
