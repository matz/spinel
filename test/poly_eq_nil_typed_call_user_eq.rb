# `x == call` where the call answers nil, on a boxed x: a program class's own
# == runs with the nil (answering what it answers, or raising), after the
# receiver and the call are read in that order.
class Gadget
  def ==(other)
    other
  end
end

class Gizmo
  def ==(other) = raise(NoMethodError, "Gizmo#== is unavailable")
end

def none
  print "."
  nil
end

def check(part)
  same = part == none
  same
end

def differ(part) = part != none

p check(1)
p check(Gadget.new)
p check(nil)
p differ(1), differ(Gadget.new), differ(nil)
begin
  p check(Gizmo.new)
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
