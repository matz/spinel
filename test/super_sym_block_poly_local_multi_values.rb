# super(&s), with s a Symbol in a value that may also be nil or another
# type, passes the Symbol's method every value the super method yields:
# the first is the receiver, the rest its arguments, as a plain call does.
class E
  def y = yield(255, 16)
  def m(a, &b) = b.call(a)
end
class F < E
  def y
    s = :to_s
    s = nil if ARGV.size > 99
    super(&s)
  end
end
p F.new.y

class G < E
  def y
    s = :to_s
    begin
    rescue StandardError
      s = { a: 1 }
    end
    super(&s)
  end
end
p G.new.y

class H < E
  def y(s) = super(&s)
end
p H.new.y(:to_s)
p H.new.y(nil) if ARGV.size > 99

class K < E
  def m(a)
    s = :upcase
    s = 1 if ARGV.size > 99
    super(a, &s)
  end
end
p K.new.m("ab")
