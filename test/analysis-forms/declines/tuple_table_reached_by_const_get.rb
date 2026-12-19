# The loop over a table of tuples is left as written: the program reaches
# the constant through const_get, which a read of it by name does not show,
# and empties it before the loop (CRuby defines no readers).
class C
  TABLE = [[:a, 1]]
end
C.const_get(:TABLE).clear
class C
  TABLE.each { |n, v| attr_reader n }
end
p C.instance_methods(false).sort
