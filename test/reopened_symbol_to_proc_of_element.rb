# A program's own Symbol#to_proc runs for a Symbol read out of a container.
class Symbol
  def to_proc = proc { |*| [:re, self] }
end
x = [:nm, 1][0]
p x.to_proc.call(1)
h = { a: :size }
h.each { |k, v| p v.to_proc.call("a") }
