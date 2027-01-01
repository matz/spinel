# A definer of the program's own that a block makes is called with no block too, and raises nothing
class Own
  define_singleton_method(:define_singleton_method) { |n| n }
  p define_singleton_method(:x)
end
