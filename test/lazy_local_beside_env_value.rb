# A lazy chain held in a local, in a program where ENV is a value: the local
# is not written (each read is fused into what forces it), and a `select`
# read through ENV's box took the unwritten slot, nil.
def home(env = ENV) = env["HOME"]
home
ary = [1, 2, 3].lazy
p ary.select { |x| x.odd? }.to_a, ary.first
endless = (1..Float::INFINITY).lazy
p endless.select { |x| x.even? }.first(3)
class Held
  def self.run
    lazy = [1, 2, 3].lazy
    [lazy.select { |x| x.odd? }.to_a, lazy.reject { |x| x.odd? }.force]
  end
end
p Held.run
e = ARGV.empty? ? ENV : { "a" => "b" }
p e.key?("PATH"), e.select { |k, v| k == "zz" }
