# A blockless `find`, `detect`, `take_while` or `drop_while` on a boxed value with no each names itself in the
# NoMethodError, not each: where the program gives String and NilClass an each of their own too (NilClass's, with no
# Enumerable, answers no find), and for take_while and drop_while in any program, whose call made an Enumerator.
class String
  include Enumerable
  def each
    return to_enum(:each) unless block_given?
    yield self
    yield "z"
  end
end

class NilClass
  def each
    yield 0
  end
end

class K
  include Enumerable
  def each
    yield 1
    yield 5
  end
end

def find0(x) = x.find
def detect0(x) = x.detect(nil)
def take0(x) = x.take_while
def drop0(x) = x.drop_while

[K.new, [1, 5], 1..5, { a: 1 }, [3, 4].each, "ab", nil, 3, 2**70, :s, 1.5, true].each do |v|
  %i[find0 detect0 take0 drop0].each do |m|
    next if v == "ab" && %i[take0 drop0].include?(m)
    e = send(m, v)
    p [m, e.class, e.next]
  rescue NoMethodError => x
    p [m, x.message, x.name]
  end
end
p take0([1, 5]).with_index { |_, i| i < 1 }, drop0(K.new).with_index { |_, i| i < 1 }
