# The list a module around the class writes is pushed to after the loop: a
# read of the constant that may change the Array. Not grafted.
module Outer
  NAMES = %w[a b]
  class Conn
    NAMES.each do |m|
      class_eval "def #{m} = :#{m}"
    end
  end
end
Outer::NAMES << "c"
p Outer::Conn.new.b, Outer::NAMES
