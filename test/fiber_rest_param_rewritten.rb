# A Fiber block's rest parameter the body writes again: bound once, as the
# Array of the resume arguments, and boxed where the body writes it a value
# of another kind
p Fiber.new { |*r| t = r; r = t; r }.resume(*[5, 6, 7])
p Fiber.new { |*r| r = r; r }.resume(5, 6)
p Fiber.new { |*r| r = [1]; r }.resume(5, 6)
f = Fiber.new { |*r| g = -> { r }; r = "s" if r.size > 5; p g.(); r = [1]; g.() }
p f.resume(5, 6)
