# Unused requires of bundled stdlib libraries whose classes are never
# referenced must not pull in the class-introspection machinery (#8401, #10592).
# absent: sp_poly_is_a sp_class_le_mod sp_user_exc_parent
require "set"
require "csv"
require "shellwords"
puts "x"
