# Exception supplies message even though the program never defines it on E.
# spinel: defer-refusals: 1:Other
# spinel: defer-message: instance_method of a builtin method
class E < StandardError
end
class Other
  def message = :other
end
def capture(klass)
  klass.instance_method(:message)
end
puts capture(Other).owner
capture(E)
