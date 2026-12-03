class C
  include A, B
  extend E
  prepend P
  include NS::Inner, A
end
module D
  include B
  include A
end
