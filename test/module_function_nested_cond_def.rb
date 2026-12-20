# A def under nested run-time ifs after a bare module_function, or under
# one if after a module_function that runs under a condition, is the
# module's: it answers where its branch ran and raises naming the module
# where none did.
module M
  module_function
  if ARGV.empty? then
    if ENV["NEVER_SET_X"]
      def m = 1
    end
    if ARGV.size < 5
      def n = 2
    else
      def n = 3
    end
  end
end
begin
  p M.m
rescue NoMethodError => e
  p e.message
end
p M.n

module N
  module_function if ARGV.empty?
  def q = 1 if ENV["NEVER_SET_X"]
  def k = 4 if ARGV.empty?
end
begin
  p N.q
rescue NoMethodError => e
  p e.message
end
p N.k
