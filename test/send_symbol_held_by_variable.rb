# An interpolated Symbol that a variable holds, put in a list whose names a
# block sends: no literal of the program spells the method.
class Box
  def width = :found
end

stem = "diw".reverse
name = :"#{stem}th"
[name].each { |m| p Box.new.send(m) }
