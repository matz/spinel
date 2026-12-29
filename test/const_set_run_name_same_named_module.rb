# A const_set of a name the run makes in a module that holds a module of its own name: each sets its own constants, read
# back by name
module Kinds
  T = %i[A B].freeze
  module Kinds
    [:T].each { |n| const_set(n, %i[Y].freeze) }
  end
  T.each { |k| const_set(k, k.to_s) }
end
%w[A B T Y].each { |n| p [n, (Kinds.const_get(n) rescue $!.class), (Kinds::Kinds.const_get(n, false) rescue $!.class)] }
p Kinds::T, Kinds::Kinds::T
