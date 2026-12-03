# A bare call in a method every object has: a reader a builtin's reopening
# declares answers it for that builtin's values, and a public_send of a Kernel
# function names the visibility every receiver finds, a class's own private
# class method of the name included, and a protected one, which names its
# class and the classes below it apart from every other receiver.
class String
  attr_reader :missing_token
end
class Object
  def probe
    begin
      missing_token
    rescue NameError
      4
    else
      9
    end
  end
  def fmt = public_send(:format, "%d", 3)
  def spf = public_send(:sprintf, "%d", 4)
  def spn
    x = public_send(:sprintf, "%d", 5)
    [x]
  end
  def spb = [1].map { public_send(:sprintf, "%d", 6) }.first
  def spbare = sprintf("%d", 8)
end
class K
  class << self
    private def format(*a) = [:k_format, a]
  end
end
class L; end
class M
  class << self
    protected def sprintf(*a) = [:m_sprintf, a]
  end
end
class M2 < M; end
module N
  class << self
    protected def sprintf(*a) = [:n_sprintf, a]
  end
end
def show
  p yield
rescue NoMethodError => e
  r = e.receiver
  p [e.message, e.name, r.is_a?(Module) ? r : r.class]
end
p "s".probe, 5.probe, Object.new.probe, :y.probe
b = ["s", 5][ARGV.size]
p b.probe
show { L.new.fmt }
show { K.fmt }
show { L.fmt }
show { 5.fmt }
show { nil.fmt }
show { [K, L.new][ARGV.size].fmt }
[L.new, M, M2, N, 5, nil, Object].each do |r|
  show { r.spf }
  show { r.spn }
  show { r.spb }
end
[L.new, 5, nil].each { |r| show { r.spbare } }
show { [M, L.new][ARGV.size].spf }
show { [L.new, M][ARGV.size].spf }
