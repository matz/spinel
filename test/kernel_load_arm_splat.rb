# `k.load(*args)` where k may be Kernel: the arm of Kernel.load, whose path
# only the run knows, does not keep the program from building, with a splat
# as without one.
class Reader
  def self.load(source) = "read #{source}"
end

module Store
  def self.load(source, *rest) = [source, rest]
end

def spread(k, args) = k.load(*args)

p spread(Reader, ["a"]), spread(Store, [1, 2, 3])
begin
  spread(Kernel, ["no such file.rb"])
rescue NotImplementedError, LoadError
  puts "not loaded"
end

def try_load(k, log)
  k.load(*(log << :args; ["no such file.rb"]))
rescue NotImplementedError, LoadError
  log
end
p try_load(Kernel, [])
