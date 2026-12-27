# An undef_method that may not run leaves a builtin parent's class methods to respond_to? with a run-time name.
class Rec < Struct.new(:a); end
class Dat < Data.define(:a); end
class Err < ArgumentError; end
class Sub < Err; end
class Gone < Struct.new(:a); end
class Later < ArgumentError
  def self.cut
    class << self; undef_method :to_tty?; end
  end
end
def ask(k, n) = k.respond_to?(n)

n = [:members, :zork][ARGV.size]
t = [:to_tty?, :zork][ARGV.size]
ARGV.size.times { class << Rec; undef_method :members; end }
if ARGV.size > 0
  class << Dat; undef_method :members; end
end
p Rec.respond_to?(n), ask(Rec, n), Dat.respond_to?(n), ask(Dat, n)

if ARGV.size == 0
  class << Err; undef_method :to_tty?; end
end
p Err.respond_to?(t), ask(Err, t), ask(Sub, t)

class << Gone; undef_method :members; end
p Gone.respond_to?(n)
Later.cut
p Later.respond_to?(t), ask(Later, t)
