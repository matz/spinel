# A send whose name is known only at run time evaluates its arguments
# before the lookup fails, as CRuby does: a name no class answers, and a
# public_send of Kernel's private function on self, raise NoMethodError
# only after the arguments ran.

def note(x)
  puts "arg #{x}"
  x
end

class O
  def known(a, b = 0, k: nil) = [a, b, k]

  def go(n)
    send(n, note("%d"), note(2))
  rescue NoMethodError => e
    puts e.message
  end

  def go_public(n)
    public_send(n, note("%s"))
  rescue NoMethodError => e
    puts e.message
  end

  def go_splat(n, xs)
    send(n, *xs.map { note(_1.to_s) })
  rescue NoMethodError => e
    puts e.message
  end

  def go_kw(n)
    public_send(n, note("7"), k: note(8))
  rescue NoMethodError => e
    puts e.message
  end
end

names = [:nope, :format, :known]
o = O.new
names.each { |n| p o.go(n) }
names.each { |n| p o.go_public(n) }
p o.go_splat(names[0], ["%d", 5])
p o.go_splat(names[2], ["%d", 6])
p o.go_kw(names[0])

def top_go(r, n)
  r.public_send(n, note(9))
rescue NoMethodError => e
  puts e.message
end
p top_go(3, [:nope, :succ][0])
p top_go(o, [:nope, :known][1])

# a double splat's operand runs too; an argument that raises stops the ones after it
class Q
  def opts = note({ q: 1 })

  def go_dsplat(n)
    public_send(n, **opts)
  rescue NoMethodError => e
    puts e.message
  end

  def go_div(n, d)
    send(n, 1 / d, note("later"))
  rescue NoMethodError, ZeroDivisionError => e
    puts "#{e.class}: #{e.message}"
  end
end
q = Q.new
p q.go_dsplat([:nope, :opts][0])
p q.go_div([:nope, :opts][0], 0)
p q.go_div([:nope, :opts][0], 1)
