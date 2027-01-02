# A signal a trap's block sends runs its own block once that one has ended,
# whichever of the two numbers is the lower, and ahead of a rescue when the
# block leaves by a raise.
a = []
trap(:USR2) { a << :two_in; Process.kill(:USR1, $$); a << :two_out }
trap(:USR1) { a << :one; Process.kill(:USR2, $$) if a.count(:one) < 3 }
Process.kill(:USR2, $$)
p a

a = []
trap(:HUP) { a << :hup }
trap(:USR2) { a << :two }
trap(:USR1) do
  a << :one_in
  Process.kill(:USR2, $$)
  Process.kill(:HUP, $$)
  1000.times { }
  a << :one_out
end
Process.kill(:USR1, $$)
p a

a = []
trap(:USR1) { a << :one }
trap(:USR2) do
  Process.kill(:USR1, $$)
  a << :two_out
  raise "left"
end
begin
  Process.kill(:USR2, $$)
rescue => e
  a << e.message
end
p a

# a block parked on its fiber lets the others run
a = []
trap(:USR1) { a << :in; Fiber.yield; a << :back }
trap(:USR2) { a << :two }
f = Fiber.new { Process.kill(:USR1, $$); a << :fiber_end }
f.resume
Process.kill(:USR2, $$)
p a
f.resume
Process.kill(:USR2, $$)
p a
