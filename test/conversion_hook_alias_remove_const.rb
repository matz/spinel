# A program that may remove a constant (here by a send) may unbind an alias: `class R` is then read as master
# reads it, as the program's own class, so the splat of a Range is not refused.
$VERBOSE = nil
module M
  R = Range
end
M.send(:remove_const, :R)
module M
  class R
    def to_a = [:own]
  end
end
def f(v) = [*v]
p f(1..3)
