# A super into BasicObject#method_missing passes the name as it was when the
# super began, when a later operand runs a proc that writes the name's variable.
def show
  yield
rescue NoMethodError => e
  p [e.name, e.message, e.args]
end

module M
  def method_missing(name, *args)
    mutate = -> { name = :changed }
    super(name, mutate.call)
  end
end
class A; include M; end
show { A.new.foo }

class B
  def method_missing(name, *args)
    mutate = -> { name = :changed }
    super(name, mutate.call)
  end
end
show { B.new.foo }

# a method of the program's runs the proc
class C
  def run(pr) = pr.call
  def method_missing(name, *args)
    mutate = proc { name = :changed; 5 }
    super(name, 1, run(mutate))
  end
end
show { C.new.foo }

# a block of a later operand writes the name
class D
  def method_missing(name, *args)
    super(name, [1, 2].map { |x| name = :changed; x + 1 })
  end
end
show { D.new.foo }

# the proc writes another variable
class E
  def method_missing(name, *args)
    other = :start
    mutate = -> { other = :changed }
    super(name, mutate.call, other)
  end
end
show { E.new.foo }

# the proc is a block-pass operand, which the super does not call
class F
  def method_missing(name, *args)
    mutate = proc { name = :changed }
    super(name, 1, &mutate)
  end
end
show { F.new.foo }

# a block-pass operand beside an operand that calls the proc
class G
  def method_missing(name, *args)
    mutate = proc { name = :changed }
    super(name, mutate.call, &mutate)
  end
end
show { G.new.foo }

# the name written before the super is the name passed
class H
  def method_missing(name, *args)
    mutate = -> { name = :before }
    mutate.call
    super(name, mutate.call)
  end
end
show { H.new.foo }
