require_relative "stackcheck"
p StackCheck.has_room
p Fiber.new { StackCheck.has_room }.resume
