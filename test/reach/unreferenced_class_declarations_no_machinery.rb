# Unreferenced classes carrying attr declarations, visibility / alias words,
# mixins, or an exception superclass keep neither the class-introspection
# machinery nor the symbol runtime (#8401, #10592).
# absent: sp_poly_is_a sp_sym_intern sp_user_exc_parent sp_NeverRef_m
module UnusedMod
  def helper
    42
  end
end

class NeverRef
  include UnusedMod
  attr_reader :a
  attr_accessor :b

  def m
    1
  end

  private :m
  alias_method :n, :m
  alias q m
end

class NeverRefErr < StandardError
end

puts "x"
