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
# the kernel calls the Proc with a block of its own: the Proc calls the
# block, keeps it, or does not use it
p c.apply_block(->(x, &b) { b.call(x) * 2 }, 5), c.apply_block(->(x) { x }, 5)
p c.apply_block(->(x, &b) { b.call(x) } >> ->(y) { y * 2 }, 5)
kept = nil
c.apply_block(->(x, &b) { kept = b }, 5)
p kept.call(10), kept.call(20)
# a break in the block of the kernel ends the call of the Proc, from a
# block of the Proc too, and the script goes on
p c.apply_break(->(x, &b) { b.call(x); :not_reached }, 2), c.apply_break(->(x) { x }, 2)
p c.apply_break(->(x, &b) { [1, 2].each { |i| b.call(i + x) }; :not_reached }, 2), c.apply(->(x) { x + 1 }, 1)
# the block of the script, which the kernel hands to the Proc
p c.apply_with(->(x, &b) { b.call(x, x + 1) }, 2) { |i, j| [i, j] }
p c.apply_with(->(x, &b) { b }, 2)
# a dup of a Proc that the kernel makes: the kernel calls it, and gives it
# as the block of another Proc
p c.apply_dup(->(x) { x * 7 }, 3), c.apply_dup(proc { |x, y| [x, y] }, 3)
p c.apply_dup_block(->(x, &b) { b.call(x) + 1 }, ->(y) { y * 2 }, 3)
p c.apply_dup_block(->(x, &b) { [b.lambda?, b.call(x, 9)] }, proc { |y| y }, 3)
# the block parameter is then a Proc other than its origin, and equal to it
original = ->(y) { y * 2 }
got = c.apply_dup_block(->(x, &b) { b }, original, 3)
p got.equal?(original), got == original, got.lambda?, got.call(4), { original => 1 }[got]
# a count of arguments up to and past the slots of the runtime
many = ->(*xs) { [xs.size, xs.first, xs.last] }
p c.apply_many(many, 0), c.apply_many(many, 64), c.apply_many(many, 65), c.apply_many(many, 200)
