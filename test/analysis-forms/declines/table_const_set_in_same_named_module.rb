# A const_set of a computed name in another body of the table's own class
# or module may set the table: the loop is not unrolled from the table as
# written.
module Kinds
  T = %i[A B].freeze
  module Kinds
    [:T].each { |n| const_set(n, %i[Y].freeze) }
  end
  T.each { |k| const_set(k, k.to_s) }
end
p Kinds.constants.sort, Kinds::Kinds.constants.sort
