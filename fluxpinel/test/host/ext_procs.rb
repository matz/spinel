# A Proc of the script as a plain argument of a method of the kernel
# (test/kernel/app.rb): the kernel calls the Proc, and the call comes back
# into the script. Only make test-host runs this file, and CRuby requires
# the kernel for its answer.

c = FxKernel.make("c")
c.bump(3)
p c.apply(->(x) { x * 3 }, 2)
p c.apply(proc { |x| "#{x}!" }, 5), c.apply(:upcase.to_proc, "a"), c.apply(c.method(:bump).to_proc, 4)
# each call has its own answer, and nil is an answer
p c.apply(->(x) { [x, x] }, 1), c.apply(->(x) { nil }, 1), c.apply(proc { |x| }, 1)
# the Proc reads and writes the locals of the script
seen = []
c.apply(->(x) { seen << x }, :a)
c.apply(->(x) { seen << x }, :b)
p seen
# a Proc that calls the kernel again
p c.apply(->(x) { c.apply(->(y) { y + x }, 10) }, 1)
# a lambda checks the count of its arguments, and a raise passes the kernel
[->(x, y) { x }, ->(x) { raise IOError, "in the Proc" }].each do |pr|
  c.apply(pr, 1)
rescue ArgumentError, IOError => e
  puts "#{e.class}: #{e.message}"
end
# a throw in the Proc reaches its catch
p catch(:done) { c.apply(->(x) { throw :done, x + 1 }, 1) }
# a break of a Proc that is no lambda has no call to end
begin
  c.apply(proc { |x| break x }, 1)
rescue LocalJumpError => e
  puts "#{e.class}: #{e.message}"
end
# a return of a lambda ends the lambda
p c.apply(lambda { |x| return x + 1 }, 1)
