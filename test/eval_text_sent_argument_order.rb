# spinel: not-cruby
# The receiver runs ahead of an argument which holds an operand first.
def note = (puts "note"; "x")
def make = (puts "make"; self)
def pick(n) = n > 0 ? "abc" : 1
s = pick(ARGV.size + 1)
begin
  make.send(:eval, s.chomp(note))
rescue NotImplementedError
  p :not_implemented
end
