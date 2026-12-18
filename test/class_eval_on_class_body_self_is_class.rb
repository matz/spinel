# `Class.class_eval do ... end` runs its block with self Class itself, as a
# `class Class` body does: it prints, names and compares as Class.
Class.class_eval do
  p self
  p name
  p equal?(Class)
  p to_s
  def hey = "hey #{name}"
end
class Class
  p inspect
  p self.class
  p is_a?(Module)
end
p String.hey
