# A trap's block parked on fiber f does not hold its signal: a delivery runs
# the block on the main fiber. That block resumes f, whose block ends, and
# back on main it holds the signal again: a delivery made inside it waits
# for it to end instead of starting the block inside itself, and f's end
# did not give main's hold away.
$log = []
def work(n) = n.times { |i| i }
trap("USR1") do
  who = $who
  $log << [:in, who]
  if who == :f
    Fiber.yield
  elsif who == :main
    $who = :f
    $f.resume
    $who = :after
    Process.kill(:USR1, $$)
    work(1000)
  end
  $log << [:out, who]
end
$f = Fiber.new { Process.kill(:USR1, $$); work(1000); :done }
$who = :f
$f.resume
$who = :main
Process.kill(:USR1, $$)
work(100_000)
p $log
p $f.alive?
