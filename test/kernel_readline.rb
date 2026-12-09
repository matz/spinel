# Kernel.readline is the bare readline
p Kernel.readline
p readline == "x"
n = 0
begin
  loop { Kernel.readline; n += 1 }
rescue EOFError => e
  puts e.message
end
p n < 100
class Src
  def readline = "own"
end
p Src.new.readline
