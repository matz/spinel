# A lazy chain held in a local, in a program where ENV is a value: the local
# is not written (each read is fused into what forces it), and the read
# through ENV's box took the unwritten slot, nil.
def home(env = ENV) = env["HOME"]
home
def chain = Enumerator::Chain.new([1, 2].each, [3].each)
lazy = [1, 2, 3].lazy
p lazy.map { |x| x * 2 }.first(2), lazy.first, lazy.select(&:odd?).map { |x| x + 1 }.force
odd = lazy.reject(&:even?)
p odd.to_a
joined = chain.lazy
p [joined.select { |x| x.odd? }.to_a, joined.filter { |x| x.even? }.force, joined.map { |x| x + 1 }.select { |x| x.odd? }.first]
e = ARGV.empty? ? ENV : { "a" => "b" }
p e.key?("PATH"), e.select { |k, v| k == "zz" }
