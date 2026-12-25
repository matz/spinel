# A private constant of the name elsewhere in the program: const_get with
# inherit off keeps a getter of its own, apart from self::NAME's.
module Hidden
  F = :hidden
  private_constant :F
end

class Base
  F = :base
end

module Outer
  F = :outer
  class Child < Base
    def self.own = const_get(:F, false)
    def self.path = self::F
  end
end

Outer::Child.own rescue nil
p Outer::Child.path
