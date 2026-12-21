# A frozen list a module around the class writes, in a program that gives
# Array a freeze of its own: the list may change. Not grafted.
module Outer
  NAMES = %w[a b].freeze
  class Conn
    NAMES.each do |m|
      class_eval "def #{m} = :#{m}"
    end
  end
  p NAMES.frozen?, Outer::NAMES.map(&:to_sym)
end
class Array
  def freeze = self
end
p Outer::Conn.new.b
