def (Thread).start = :custom
def Thread.new = :own_new

p Thread.start
p Thread.new
p Thread.fork { :forked }.value
