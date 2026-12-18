# A const_set of a computed name under a block that rebinds self
# (module_eval) may set the table itself: the loop is not unrolled from the
# table as written.
module Kinds
  T = %i[A B].freeze
  module Inner
    Kinds.module_eval { [:T].each { |n| const_set(n, %i[X].freeze) } }
  end
  T.each { |k| const_set(k, k.to_s) }
end
p Kinds.constants.sort
