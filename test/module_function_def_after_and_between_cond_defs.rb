# A def that `&&` or `||` guards, among defs of the same name under run-time
# ifs, with module_function over them: the arm whose condition ran answers
# M.m, and NoMethodError where none ran.
module M
  module_function
  if ENV["NEVER_SET"]
    def m = 1
  end
  ARGV.size > 99 && (def m = 3)
  if ENV["NEVER_SET_EITHER"]
    def m = 2
  end
end
begin
  p M.m
rescue NoMethodError
  puts "NoMethodError"
end

module N
  module_function
  if ENV["NEVER_SET"]
    def n = 1
  end
  [1].size > 0 && (def n = 3)
  ARGV.size < 99 || (def n = 4)
end
p N.n

class K
  if ENV["NEVER_SET"]
    def k = 1
  end
  [1].size > 0 and def k = 5
  if ENV["NEVER_SET_EITHER"]
    def k = 2
  end
end
p K.new.k

module L
  module_function
  if ENV["NEVER_SET"]
    def l = 1
  end
  [].size > 0 || (def l = 6)
end
p L.l
