# A method that passes its parameter as a block (`run(&task)`), called
# with a Symbol by a send of a name the run gives, takes that Symbol's
# to_proc, also beside calls of it written with another Symbol and a
# lambda.
class Queue2
  def initialize = @out = []
  def <<(task)
    run(&task)
  end
  def run(&b) = @out << b.call("ab")
  def out = @out
end
q = Queue2.new
q << :upcase
q << ->(s) { s * 2 }
q.__send__((ARGV.empty? ? :<< : :itself), :reverse)
q.public_send([:<<, :itself][ARGV.size], :capitalize)
p q.out
