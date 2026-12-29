# A class body's loop over an Array literal that names classes with
# const_set unrolls only while Array#each is the builtin one. Here the
# program prepends a module with an each of its own to Array, ahead of
# Array's in the lookup, so CRuby defines Nine, not One. The loop is left
# as written, and const_set sets the name the run gives.
module Nine
  def each; yield "Nine"; self; end
end
class Array
  prepend Nine
end
module M
  class Base; end
  %w[One].each { |n| const_set(n, Class.new(Base)) }
end
p M.constants.sort
