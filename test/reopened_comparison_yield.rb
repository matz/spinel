# The proc form returns a box here. Safe navigation skips the argument.
class Float
  def ==(other)
    block_given? ? yield(other) : false
  end
end
def argument
  puts :arg
  nil
end
def f(v)
  p(v.==(argument) ? :yes : :no)
  p [v&.==(argument), v.==(argument)]
end
f(1.0)
f(nil)
