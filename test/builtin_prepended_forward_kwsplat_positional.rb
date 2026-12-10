# A prepended initialize without a keyword rest receives a non-empty `**h`
# as a positional Hash argument and forwards it to Hash#initialize as the
# default value, rather than reading `capacity:` out of it.
module Rest
  def initialize(*a) = super
end
Hash.prepend(Rest)
h = { capacity: 3 }
p Hash.new(**h).default
