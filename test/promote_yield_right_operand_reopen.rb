# promote-only: a program's own Float#- with a yield on its right answers its
# method's value, not a Float's difference.
class Float
  def -(other) = 42
end

def short(x) = 1.5 - yield(x)
p short(1) { |x| x }
p short(1) { |x| x + 0.5 }
