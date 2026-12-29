# A class of the program's that defines one? itself, beside builtin receivers
# and an Enumerable of the program's, with the block passed on and written out.
class Own
  def one? = yield(41)
end

class Inc
  include Enumerable
  def each
    yield 1
    yield 41
  end
end

def fwd(t, &b) = t.one?(&b)

all = [Own.new, [1, 41, 2], [41, 41], [], Inc.new, { 41 => 1 }, 40..42, [41].each]
all.each { |t| p fwd(t) { |x| x == 41 } }
all.each { |t| p t.one? { |x| x == 41 } }
begin
  fwd(41) { |x| x }
rescue NoMethodError => e
  puts e.message
end
