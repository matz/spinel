def (Thread).start = :custom

p Thread.start
p Thread.fork { :forked }.value
