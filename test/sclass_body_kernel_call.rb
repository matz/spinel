# A Kernel function called with no receiver in a `class << self` body runs
# where it stands, beside the declarations the body makes.
class UnrelatedLogger
  def warn(*a) = puts("unrelated #{a.inspect}")
end

$fmt = "%04d\n"
class K
  class << self
    attr_accessor :conf
    at_exit { puts "bye from the singleton class body" }
    srand(7)
    limit = Integer("4")
    printf("%d\n", limit)
    printf($fmt, ($fmt = "%d\n"; 1))
    warn
    warn "warned" if limit > 9
    loop { break }
    catch(:done) { throw :done }
    puts format("%03d", limit)
    def twice(n) = n * 2
    private
    def hidden = 1
  end
end

K.conf = 3
p K.conf, K.twice(4)
p K.respond_to?(:hidden)
module M
  class << self
    at_exit { puts "bye from M" }
    raise "not raised" if K.conf != 3
  end
end
puts "end of main"
