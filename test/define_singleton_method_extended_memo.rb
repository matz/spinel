# Memoization through a define_singleton_method in a module's method that a
# class extends: the first call builds the Hash and defines `memo` over it on
# the class, later calls answer that Hash.
module M
  def memo
    map = {}
    define_singleton_method(:memo) { map }
    map
  end
end

class A
  extend M
end

A.memo[:x] = 1
p A.memo
