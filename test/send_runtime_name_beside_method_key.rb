# A send of a run-time name reaches Object#method where the program spells the name as a value one may hold. The key a Hash is
# asked for, and the name another send is written with, are none.
class Box
  def size = 3
  def add(n) = n + 1
end

def form(opts) = opts.fetch(:method, :post)

p form({ action: "/x" }), form({ method: :get })
b = Box.new
p b.__send__(:method, :add).call(4)
n = [:size, :add][ARGV.size]
p b.send(n)
p b.send([:add, :size][ARGV.size], 7)
