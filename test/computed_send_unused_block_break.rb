# A send of a name built at run time, given a block with a break: the methods
# that never run it answer as without it, the ones that do end at the break.
class String
  def shout? = true
end
s = "abc"
%w[frozen empty shout ascii_only].each { |q| p s.public_send("#{q}?") { |*| break 9 } }
class Lamp
  def on_a = 1
  def on_b = yield + 1
  def on_c(&b) = b
end
%w[a b].each { |q| p Lamp.new.send("on_#{q}") { |*| 4 } }
%w[a b].each { |q| p Lamp.new.send("on_#{q}") { |*| break 9 } }
p Lamp.new.public_send("on_#{"c"}") { 3 }.call
