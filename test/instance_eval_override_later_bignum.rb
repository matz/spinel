# An Integer override that is not there yet at a mixed call has no part in it: a Bignum takes the builtin's
class Own
  def instance_eval = yield(:own)
end
def run = [Own.new, 2**70, 4].each { |v| p(v.instance_eval { |x| x }) }
run
def install
  Integer.class_eval do
    def instance_eval = yield(self + 1)
  end
end
install if ARGV.size > 5
