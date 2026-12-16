# A rescue modifier whose fallback is a sequence that ends in nil: the
# statements run, and the value is the nil of the expression's own type.
def text(n) = n > 0 ? "a" * n : raise(ArgumentError, "no text")
def list(n) = n > 0 ? [n] : raise(ArgumentError, "no list")
def table(n) = n > 0 ? { "n" => n } : raise(ArgumentError, "no table")

[1, 0].each do |n|
  a = text(n) rescue (puts $!.message; nil)
  p a, a&.length
  b = list(n) rescue (puts $!.message; nil)
  p b
  c = table(n) rescue (puts $!.message; nil)
  p c
end
