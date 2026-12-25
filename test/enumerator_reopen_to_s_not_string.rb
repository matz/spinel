# A reopened to_s that gives no String leaves the default text in
# interpolation and puts.
class Enumerator
  def to_s = $k == 0 ? nil : $k == 1 ? 7 : "my é #{size}"
end
class Array
  def to_s = 7
end
def make
  $made = ($made || 0) + 1
  [1, 2].each
end
def show(v) = "<#{v}>".sub(/0x\h+/, "X")
class H
  def initialize = @e = 1.step(5, 2)
  def show = "#{@e}|#{@e}".gsub(/0x\h+/, "X")
end
3.times do |k|
  $k = k
  e = [1, 2].each
  a = 1.step(5, 2)
  p "<#{e}>"[0, 14], "#{a}".sub(/0x\h+/, "X")
  puts "#{e}"[0, 13]
  p show(e), H.new.show
  p "#{make}".sub(/0x\h+/, "X"), $made
  l = -> { "#{e}".sub(/0x\h+/, "X") }
  p l.()
  p [1, 2].map { "#{a}".sub(/0x\h+/, "X") }
end
p "<#{[1, 2]}>".sub(/0x\h+/, "X"), "#{["a"]}".sub(/0x\h+/, "X")
