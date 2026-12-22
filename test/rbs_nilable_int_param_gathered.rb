# A parameter a signature types as an Integer that may be nil, on a def under a
# condition (whose dispatcher hands its arguments on gathered): the element
# goes into the nilable slot as it is, nil and all.
if ARGV.size < 100
  #: (?Integer?) -> Integer
  def bump(n = nil)
    n.nil? ? 0 : n + 1
  end
end
p bump
p bump(nil)
p bump(2)
