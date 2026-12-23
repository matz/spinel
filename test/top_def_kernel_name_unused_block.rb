# A top-level def named like a Kernel function (sleep, abort, exit),
# called with a block it does not use, runs the program's method.
def sleep(n, &block) = [:mine, n]
p sleep(2) { 3 }

def abort(n, &block) = :aborted_not
p abort(2) { }

def exit(n, &block) = [:mine, n, block_given?]
p exit(2) { 3 }
p exit(4)

class K
  def go = sleep(1) { 2 }
end
p K.new.go

class Own
  def sleep(n) = [:own, n]
  def go = sleep(1) { 2 }
end
p Own.new.go
