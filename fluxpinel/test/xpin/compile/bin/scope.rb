# A program that spinel stops on with no count of refusals: `binding` as
# an object.
def scope
  total = ARGV.size + 10
  binding
end

b = scope
p b.local_variable_get(:total)
p b.local_variables
