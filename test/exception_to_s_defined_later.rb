# A to_s or message that a class gets later in the program answers only from there on: ahead of it an exception shows
# Exception's own text, and an object the default one, whether its class is known by its type or only at run time.
class Ex < StandardError
end
class Sub < Ex
end
class Fx < StandardError
  def to_s = "fx1"
end
def show(e)
  puts "#{e}|#{e.message}|#{e.to_s}|" + e.full_message(highlight: false).lines.first.split(": ").last
end
def boom(k)
  raise k, "m"
rescue => e
  puts "#{e} #{e.message}"
  puts "#{$!}"
end
all = [Ex.new, Sub.new("s"), Fx.new("f"), 1]
3.times { |i| puts "#{all[i]}"; puts all[i].message if i < 3 }
show(Ex.new("q"))
show(Sub.new)
show(Fx.new("q"))
boom(Ex)
boom(Sub)
class Ex
  def to_s = "late:" + super
end
3.times { |i| puts "#{all[i]}"; puts all[i].message if i < 3 }
show(Ex.new("q"))
show(Sub.new)
boom(Ex)
boom(Sub)
class Fx
  def to_s = "fx2"
end
show(Fx.new("q"))
class Sub
  def message = "submsg"
end
puts all[1].message, "#{all[1]}"
show(all[1])
boom(Sub)
puts [all[0], all[1]].join(",")
puts all[0..2].map(&:to_s).inspect

class Plain
end
plain = [Plain.new, 1][0]
puts "#{plain}"[0, 8]
class Plain
  def to_s = "plain"
end
puts "#{plain}"

class Redone < StandardError
  def to_s = "early"
end
redone = Redone.new
puts redone.message, "#{redone}", redone.to_s
class Redone
  def to_s = "again"
end
puts redone.message, "#{redone}", redone.to_s
