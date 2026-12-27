# A boxed `when` pattern whose Object#=== is not typed for an Array subject
# is false there, as the pattern written directly is.
class Object
  def ===(o) = o == 1
end
class C; end
class D; end
p C.new === 1
case [1]
when C.new then puts "a"
else puts "no"
end
case [1]
when [C.new, D.new][ARGV.size] then puts "a"
else puts "no"
end
