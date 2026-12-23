# `!` on an IO is false, and true where the variable holds nil.
def closed_or(io) = !io

r, w = IO.pipe
p !w
p w.!
p closed_or(w)
p (not r)
x = !r
p x
p !!w

# the IO or nil that wait_readable and wait_writable return
ready = w.wait_writable(1)
p !ready
puts "not writable" if !ready
puts "writable" if !ready || w.wait_writable(1)
idle = r.wait_readable(0)
p !idle
puts "no bytes" if !idle && ready
puts "no bytes" unless !(!idle)
w.close
r.close

file = File.open(__FILE__)
p !file, !file && true, !file || :other
file.close
p [!file, !$stdout, !STDERR]
