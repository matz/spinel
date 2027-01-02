# A Fiber keeps its own $~ (and $1..), saved at each switch away and put back
# when it runs again. The slot is made only once a fiber has a match to keep:
# a fiber that never matched has none, and switching to it reads as no match.
# Each case crosses that boundary: a fiber that never matches beside one that
# does, a fiber whose first match comes after its first switch, a match the
# fiber then clears, and the main fiber's own match across all of them.
"main-42" =~ /main-(\d+)/

never = Fiber.new do
  3.times do |i|
    p [:never, i, $~ && $~[0], $1]
    Fiber.yield
  end
end

late = Fiber.new do
  p [:late, :before, $~ && $~[0]]
  Fiber.yield
  "late-7" =~ /late-(\d)/
  p [:late, :matched, $1]
  Fiber.yield
  p [:late, :kept, $1]
  "nothing" =~ /zzz/
  p [:late, :cleared, $~, $1]
  Fiber.yield
  p [:late, :still_cleared, $~]
end

early = Fiber.new do
  "early-1" =~ /early-(\d)/
  loop do
    p [:early, $1]
    Fiber.yield
  end
end

3.times do |round|
  never.resume
  late.resume if late.alive?
  early.resume
  p [:main, round, $1]
end
late.resume if late.alive?
p [:main, :end, $~[0], $1]
