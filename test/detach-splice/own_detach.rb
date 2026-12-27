# A method of the program's own named detach, beside a computed send on a
# constant only the run names: no Process.detach, so no Thread.
module Co
  def self.detach(slot)
    slot + 1
  end
end
puts Co.detach(ARGV.size)
k = Object.const_get(ARGV[0] || "Integer")
p k.send((ARGV[1] || "name").to_sym)
