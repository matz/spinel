# `c.abort(*a)` and `c.exit(*a)` where c may be Kernel or an object of a
# class with its own abort / exit taking a splat: the Kernel arm of the
# class-value split, `Kernel.abort(*a)`, kept the splat whole because the
# program defines abort(*a), and the C call took the Array for the message
# (the generated C did not compile).
class Runner
  def abort(*a) = "runner abort #{a.inspect}"
  def exit(*a) = "runner exit #{a.inspect}"
end

def stop(c, *a) = c.abort(*a)
def leave(c, *a) = c.exit(*a)

p stop(Runner.new, 1, 2)
p leave(Runner.new, 3)
begin
  leave(Kernel, 4)
rescue SystemExit => e
  p [:exit, e.status]
end
$stderr = $stdout
begin
  stop(Kernel, "bye")
rescue SystemExit => e
  p [:abort, e.status, e.message]
end
