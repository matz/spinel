# A module prepended onto Fiber both plainly and under a condition: its
# ivars live in the fiber's storage, as for a plain prepend alone
module Annotation
  def annotate(a)
    @annotation = a
  end
  def annotation
    @annotation
  end
end
Fiber.prepend(Annotation)
class Fiber
  prepend Annotation unless ARGV.size < 100
  def seen = :seen
end
f = Fiber.new { 1 }
p f.annotation
f.annotate(:x)
p f.annotation
p f.seen
p f.resume
