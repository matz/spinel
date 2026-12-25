class Q
  def self.puts(*a) = Kernel.puts("Q:" + a.join)
  puts "hi"
  p 1
  def self.p(*a) = Kernel.puts("Qp:" + a.inspect)
  p 2
  self.p 3
end
