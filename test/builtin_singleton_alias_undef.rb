# spinel: not-cruby -- CRuby binds the name again
# An undef of other names elsewhere in the program leaves an unsupported
# builtin singleton alias rebind on the run-time NotImplementedError path.
class Extra
  def x = 1
  def y = 2
  def z = 3
  undef x
  undef y, z
end

def try
  yield
rescue NotImplementedError => e
  puts e.message
end

try do
  class Time
    class << self
      def now_with(*args) = now_without(*args)
      alias_method :now_without, :now
      alias_method :now, :now_with
    end
  end
end
p Time.now.class, Time.now_without.class
e = Extra.new
p((e.x rescue :no_x))
p((e.y rescue :no_y))
p((e.z rescue :no_z))
